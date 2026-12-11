#include "TuneBenchSubsystem.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "ContentStreaming.h"
#include "Engine/Engine.h"
#include "Engine/StaticMeshActor.h"
#include "Components/DecalComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "UObject/UObjectIterator.h"
#include "EngineUtils.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/GameUserSettings.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/EngineVersion.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RHIGlobals.h"
#include "RenderUtils.h"
#include "ShaderCompiler.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "UnrealClient.h"
#include "WorldPartition/WorldPartitionSubsystem.h"
#include "Features/IModularFeatures.h"
#include "Performance/LatencyMarkerModule.h"
#include "ReflexBlueprint.h"
#include "DLSSLibrary.h"

DEFINE_LOG_CATEGORY_STATIC(LogTuneBench, Log, All);

namespace
{
	// Sequence seconds between the points visited before the measured part.
	constexpr double VisitStep = 2.5;
	// Shortest and longest stay at one visited point.
	constexpr double MinVisit = 0.5;
	constexpr double MaxVisit = 20.0;
	// The very first point also waits for the level itself, so it gets more time.
	constexpr double MaxFirstVisit = 240.0;
	// Stay at a point before its picture is taken, so lighting has settled.
	constexpr double SurveyVisit = 2.5;
	// Rest at the first frame before measuring starts.
	constexpr double SettleTime = 3.0;
	// Time the picture takes to dim once measuring is over.
	constexpr double FadeTime = 2.0;
	// Written into every result. Raised whenever a change can move the score.
	const TCHAR* const BenchmarkVersion = TEXT("1.3");
	// Longest wait before measuring, and how long frames must have been even by then.
	constexpr double MaxSettle = 60.0;
	constexpr double CalmTime = 3.0;
	// Closing view of the logo: time to turn to it and time it is held before the picture dims.
	constexpr double OutroTurnTime = 2.5;
	constexpr double OutroHoldTime = 2.0;
	constexpr float OutroFieldOfView = 70.0f;

	void SetVar(const TCHAR* Name, int32 Value)
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			Var->Set(Value, ECVF_SetByConsole);
		}
	}

	FString Escape(const FString& In)
	{
		return In.Replace(TEXT("\\"), TEXT("\\\\")).Replace(TEXT("\""), TEXT("\\\""));
	}

	// Mean rate of the slowest share of frames, in frames per second.
	double LowFps(const TArray<float>& Sorted, double Share)
	{
		const int32 Count = FMath::Max(1, FMath::CeilToInt32(Sorted.Num() * Share));
		double Sum = 0.0;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Sum += Sorted[Sorted.Num() - 1 - Index];
		}
		return Sum > 0.0 ? Count / Sum : 0.0;
	}

	struct FStats
	{
		double Total = 0.0;
		double Average = 0.0;
		double Low1 = 0.0;
		double Low01 = 0.0;
		double Best = 0.0;
		double Worst = 0.0;
		int32 Score = 0;
	};

	FStats Measure(const TArray<float>& Frames)
	{
		FStats Stats;
		for (const float Frame : Frames)
		{
			Stats.Total += Frame;
		}
		TArray<float> Sorted = Frames;
		Sorted.Sort();
		Stats.Average = Frames.Num() / Stats.Total;
		Stats.Low1 = LowFps(Sorted, 0.01);
		Stats.Low01 = LowFps(Sorted, 0.001);
		Stats.Worst = 1000.0 * Sorted.Last();
		Stats.Best = 1000.0 * Sorted[0];
		// Average frame rate carries most of the weight, the slowest 1% the rest,
		// so a run that stutters scores below a smooth one with the same average.
		Stats.Score = FMath::RoundToInt32((0.75 * Stats.Average + 0.25 * Stats.Low1) * 100.0);
		return Stats;
	}
}

bool UTuneBenchSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if UE_BUILD_SHIPPING
	// The packaged build is the benchmark: it always runs it.
	return Super::ShouldCreateSubsystem(Outer);
#else
	return FParse::Param(FCommandLine::Get(), TEXT("TCBench")) && Super::ShouldCreateSubsystem(Outer);
#endif
}

bool UTuneBenchSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UTuneBenchSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTuneBenchSubsystem, STATGROUP_Tickables);
}

void UTuneBenchSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	const TCHAR* Cmd = FCommandLine::Get();
	OutFile = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("TuneMark.json"));
	FParse::Value(Cmd, TEXT("TCBenchOut="), OutFile);
	// The name Tune Center passes when it starts the benchmark and waits for the result.
	FParse::Value(Cmd, TEXT("TuneCenterResult="), OutFile);
	SequencePath = TEXT("/Game/Custom/Sequences/ElectricDreams_Env/ElectricDreams_Env_PerfTest.ElectricDreams_Env_PerfTest");
	FParse::Value(Cmd, TEXT("TCBenchSequence="), SequencePath);

	int32 Value = 0;
	if (FParse::Value(Cmd, TEXT("TCBenchSeconds="), Value))
	{
		Seconds = FMath::Clamp(Value, 5, 600);
		bRange = true;
	}
	if (FParse::Value(Cmd, TEXT("TCBenchStart="), Value))
	{
		Start = FMath::Max(Value, 0);
		End = Start + Seconds;
	}
	float EndValue = 0.0f;
	if (FParse::Value(Cmd, TEXT("TCBenchEnd="), EndValue))
	{
		End = EndValue;
	}
	if (FParse::Value(Cmd, TEXT("TCBenchRT="), Value))
	{
		bRayTracing = Value != 0;
	}
	if (FParse::Value(Cmd, TEXT("TCBenchDLSS="), Value))
	{
		bDLSS = Value != 0;
	}
	if (FParse::Value(Cmd, TEXT("TCBenchReflex="), Value))
	{
		Reflex = FMath::Clamp(Value, 0, 2);
	}
	if (FParse::Value(Cmd, TEXT("TCBenchQuality="), Value))
	{
		Quality = FMath::Clamp(Value, 0, 4);
	}
	if (FParse::Value(Cmd, TEXT("TCBenchScale="), Value))
	{
		Scale = FMath::Clamp(Value, 25, 200);
	}
	float RockValue = 0.0f;
	if (FParse::Value(Cmd, TEXT("TCBenchRockYaw="), RockValue))
	{
		RockYaw = RockValue;
	}
	if (FParse::Value(Cmd, TEXT("TCBenchRockKind="), Value))
	{
		RockKind = FMath::Clamp(Value, 1, 7);
	}
	if (FParse::Value(Cmd, TEXT("TCBenchRockScale="), RockValue))
	{
		RockScale = RockValue;
	}
	if (FParse::Value(Cmd, TEXT("TCBenchRockLogo="), RockValue))
	{
		RockLogoSize = RockValue;
	}
	if (FParse::Value(Cmd, TEXT("TCBenchOutro="), RockValue))
	{
		OutroDistance = RockValue;
	}
	if (FParse::Value(Cmd, TEXT("TCBenchRockSink="), RockValue))
	{
		RockSink = RockValue;
	}
	bSeen = FParse::Param(Cmd, TEXT("TCBenchSeen"));
	float ShotValue = 0.0f;
	if (FParse::Value(Cmd, TEXT("TCBenchShots="), ShotValue))
	{
		ShotEvery = FMath::Max(ShotValue, 0.2f);
	}
	if (FParse::Value(Cmd, TEXT("TCBenchSurvey="), Value))
	{
		Survey = FMath::Clamp(Value, 2, 500);
	}

	Begin();
}

void UTuneBenchSubsystem::Begin()
{
	if (UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr)
	{
		Settings->SetOverallScalabilityLevel(Quality);
		Settings->SetVSyncEnabled(false);
		Settings->SetFrameRateLimit(0.0f);
		Settings->ApplyNonResolutionSettings();
	}
	SetVar(TEXT("r.VSync"), 0);
	SetVar(TEXT("t.MaxFPS"), 0);
	SetVar(TEXT("r.ScreenPercentage"), Scale);
	// The result has to say how the picture was really lit. A card or a driver without hardware
	// ray tracing makes the engine fall back to software tracing on its own, which is a
	// different workload with a different score, so the request is dropped here and not
	// carried into the result.
	bRayTracingSupported = IsRayTracingEnabled();
	bRayTracing = bRayTracing && bRayTracingSupported;
	SetVar(TEXT("r.Lumen.HardwareRayTracing"), bRayTracing ? 1 : 0);

	// NVIDIA Reflex. Without -TCBenchReflex the run is what it always was: no low latency mode
	// and no latency markers. 0 sends only the markers, so latency can be measured from outside
	// with Reflex off; 1 turns the low latency mode on, 2 adds boost. The result says what really
	// ran: on a card or a driver without Reflex the mode stays off.
	// With the NVIDIA Streamline plugin in the build its Reflex takes the place of the engine's
	// own; it sends latency markers unless told not to, so they are set here either way.
	SetVar(TEXT("t.Streamline.Reflex.EnableLatencyMarkers"), Reflex >= 0 ? 1 : 0);
	SetVar(TEXT("t.Streamline.Reflex.Mode"), FMath::Max(Reflex, 0));
	SetVar(TEXT("t.Streamline.Reflex.Enable"), Reflex >= 1 ? 1 : 0);
	bReflexAvailable = UReflexBlueprintLibrary::GetReflexAvailable();
	UReflexBlueprintLibrary::SetReflexMode(Reflex == 2 ? EReflexMode::EnabledPlusBoost : Reflex == 1 ? EReflexMode::Enabled : EReflexMode::Disabled);
	for (ILatencyMarkerModule* Markers : IModularFeatures::Get().GetModularFeatureImplementations<ILatencyMarkerModule>(ILatencyMarkerModule::GetModularFeatureName()))
	{
		Markers->SetEnabled(Reflex >= 0);
	}
	switch (UReflexBlueprintLibrary::GetReflexMode())
	{
	case EReflexMode::Enabled: ReflexRan = TEXT("on"); break;
	case EReflexMode::EnabledPlusBoost: ReflexRan = TEXT("boost"); break;
	default: ReflexRan = Reflex >= 0 ? TEXT("markers") : TEXT("off"); break;
	}
	UE_LOG(LogTuneBench, Display, TEXT("Reflex: asked %d, available %d, ran %s"), Reflex, bReflexAvailable ? 1 : 0, *ReflexRan);

	// NVIDIA DLSS, only when asked for with -TCBenchDLSS=1. The rendering resolution stays what
	// -TCBenchScale says: 100 is DLAA, 67 is the Quality mode, 50 Performance. It replaces the
	// engine's own anti-aliasing and upscaling, so it is a different workload with its own score.
	bDLSSSupported = UDLSSLibrary::IsDLSSSupported();
	bDLSS = bDLSS && bDLSSSupported;
	UDLSSLibrary::EnableDLSS(bDLSS);
	UE_LOG(LogTuneBench, Display, TEXT("DLSS: supported %d, ran %d"), bDLSSSupported ? 1 : 0, bDLSS ? 1 : 0);

	ULevelSequence* Sequence = LoadObject<ULevelSequence>(nullptr, *SequencePath);
	if (!Sequence)
	{
		Fail(FString::Printf(TEXT("camera sequence not found: %s"), *SequencePath));
		return;
	}

	FMovieSceneSequencePlaybackSettings Playback;
	Playback.bDisableMovementInput = true;
	Playback.bDisableLookAtInput = true;
	Playback.bHidePlayer = true;
	Playback.bHideHud = true;
	Playback.bPauseAtEnd = true;

	ALevelSequenceActor* Actor = nullptr;
	Player = ULevelSequencePlayer::CreateLevelSequencePlayer(GetWorld(), Sequence, Playback, Actor);
	SequenceActor = Actor;
	if (!Player)
	{
		Fail(TEXT("camera sequence could not be started"));
		return;
	}

	SequenceLength = Player->GetDuration().AsSeconds();
	if (SequenceLength <= 1.0)
	{
		Fail(TEXT("camera sequence is empty"));
		return;
	}

	if (Survey > 0)
	{
		// Pictures cover the whole sequence unless a stretch was asked for.
		const double Last = SequenceLength - 0.1;
		const double From = bRange ? FMath::Min(Start, Last) : 0.0;
		const double To = bRange ? FMath::Min(Start + Seconds, Last) : Last;
		for (int32 Index = 0; Index < Survey; ++Index)
		{
			Points.Add(From + (To - From) * Index / (Survey - 1));
		}
	}
	else
	{
		// The stretch between Start and End is played over exactly Seconds, so the speed
		// stays close to the one the sequence was made for.
		Start = FMath::Min(Start, SequenceLength - 2.0);
		End = FMath::Clamp(End, Start + 1.0, SequenceLength);
		const double Rate = (End - Start) / Seconds;
		Player->SetPlayRate(static_cast<float>(Rate));
		// The route is visited up to the point where the measured part ends; the run closes there.
		for (double Time = Start; Time < End; Time += VisitStep)
		{
			Points.Add(Time);
		}
		Points.Add(End);
		EndPoint = Points.Num() - 1;
		Frames.Reserve(static_cast<int32>(Seconds * 400.0));
		ShowOverlay();
	}

	Boulder = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Megascans/3D_Assets/MossyForestBoulder/SM_MossyForestBoulder_%02d.SM_MossyForestBoulder_%02d"), RockKind, RockKind));
	LogoDecal = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/TuneBench/Decal/M_TuneDecal.M_TuneDecal"));

	// Parts of the world load in around the camera, so each one is tidied as it arrives.
	for (ULevel* Level : GetWorld()->GetLevels())
	{
		Tidy(Level, GetWorld());
	}
	TidyHandle = FWorldDelegates::LevelAddedToWorld.AddUObject(this, &UTuneBenchSubsystem::Tidy);
	if (UWorldPartitionSubsystem* Partition = GetWorld()->GetSubsystem<UWorldPartitionSubsystem>())
	{
		Partition->RegisterStreamingSourceProvider(this);
	}
	// Room for the detailed versions of everything along the route, so they are not thrown out
	// and fetched again while the camera flies.
	SetVar(TEXT("r.Nanite.Streaming.StreamingPoolSize"), 1536);
	// Nothing in the run is driven by physics: the camera follows a recorded path. With the
	// simulation left on, the engine rebuilds the collision lookup structure of the whole level
	// some seconds after loading and copies it over in one frame, which froze the packaged build
	// for about five seconds in the middle of every run.
	GetWorld()->bShouldSimulatePhysics = false;

	// Engine warnings printed over the picture do not belong in a benchmark run.
	GEngine->bEnableOnScreenDebugMessages = false;
	GAreScreenMessagesEnabled = false;

	UE_LOG(LogTuneBench, Display, TEXT("sequence %.2f s, run %.1f-%.1f s, %d points to visit, ray tracing %d, quality %d, scale %d"),
		SequenceLength, Start, Survey > 0 ? Points.Last() : End, Points.Num(), bRayTracing ? 1 : 0, Quality, Scale);

	Point = 0;
	Jump(Points[0]);
	Enter(EPhase::Visit);
}

void UTuneBenchSubsystem::Jump(double SequenceTime)
{
	Player->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(static_cast<float>(SequenceTime), EUpdatePositionMethod::Jump));
}

void UTuneBenchSubsystem::Enter(EPhase Next)
{
	Phase = Next;
	PhaseStart = FPlatformTime::Seconds();
	PhaseFrames = 0;
	ShotFrames = -1;
}

bool UTuneBenchSubsystem::SceneReady() const
{
	if (GShaderCompilingManager && GShaderCompilingManager->IsCompiling())
	{
		return false;
	}
	if (IStreamingManager::Get().GetRenderAssetStreamingManager().GetNumWantingResources() > 0)
	{
		return false;
	}
	if (const UWorld* World = GetWorld())
	{
		if (UWorldPartitionSubsystem* Partition = World->GetSubsystem<UWorldPartitionSubsystem>())
		{
			return Partition->IsAllStreamingCompleted();
		}
	}
	return true;
}

void UTuneBenchSubsystem::TickVisit(double Now)
{
	const double Waited = Now - PhaseStart;

	// A picture was asked for: give it a few frames to be written, then move on.
	if (ShotFrames >= 0)
	{
		if (++ShotFrames < 4)
		{
			return;
		}
	}
	else
	{
		const double Shortest = Survey > 0 ? SurveyVisit : MinVisit;
		const double Longest = Point == 0 ? MaxFirstVisit : MaxVisit;
		const bool bLoaded = Waited >= Shortest && PhaseFrames >= 4 && SceneReady();
		if (!bLoaded && Waited < Longest)
		{
			return;
		}
		if (Survey > 0)
		{
			// A minimised window has no picture to save; wait until it is shown again.
			if (!GEngine->GameViewport || !GEngine->GameViewport->Viewport || GEngine->GameViewport->Viewport->GetSizeXY().X < 64)
			{
				return;
			}
			FVector Where = FVector::ZeroVector;
			if (const APlayerController* Controller = GetWorld()->GetFirstPlayerController())
			{
				if (Controller->PlayerCameraManager)
				{
					Where = Controller->PlayerCameraManager->GetCameraLocation();
				}
			}
			const FString File = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("TuneBenchSurvey"),
				FString::Printf(TEXT("%03d_%05.1fs.png"), Point, Points[Point]));
			FScreenshotRequest::RequestScreenshot(File, false, false);
			// How close each mesh and each texture comes to the camera anywhere on the route:
			// the distance from the camera to the nearest edge of whatever uses it.
			{
				TMap<UMaterialInterface*, TArray<UTexture*>> TexturesOf;
				for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
				{
					if (It->GetWorld() != GetWorld() || !It->IsRegistered() || !It->GetStaticMesh())
					{
						continue;
					}
					const float Gap = FMath::Max(0.0, FVector::Dist(It->Bounds.Origin, Where) - It->Bounds.SphereRadius);
					float& Mesh = Nearest.FindOrAdd(It->GetStaticMesh()->GetPackage()->GetName(), TNumericLimits<float>::Max());
					Mesh = FMath::Min(Mesh, Gap);
					TArray<UMaterialInterface*> Materials;
					It->GetUsedMaterials(Materials);
					for (UMaterialInterface* Material : Materials)
					{
						if (!Material)
						{
							continue;
						}
						TArray<UTexture*>* Textures = TexturesOf.Find(Material);
						if (!Textures)
						{
							Textures = &TexturesOf.Add(Material);
							Material->GetUsedTextures(*Textures);
						}
						for (const UTexture* Texture : *Textures)
						{
							if (Texture)
							{
								float& Near = Nearest.FindOrAdd(Texture->GetPackage()->GetName(), TNumericLimits<float>::Max());
								Near = FMath::Min(Near, Gap);
							}
						}
					}
				}
			}
			// Meshes and textures in memory at this point of the route.
			for (TObjectIterator<UStaticMesh> It; It; ++It)
			{
				Used.Add(It->GetPackage()->GetName());
			}
			for (TObjectIterator<UTexture> It; It; ++It)
			{
				Used.Add(It->GetPackage()->GetName());
			}
			// Saved after every point, so an interrupted run still leaves what it measured.
			{
				TArray<FString> Lines;
				for (const TPair<FString, float>& Pair : Nearest)
				{
					Lines.Add(FString::Printf(TEXT("%s|%.0f"), *Pair.Key, Pair.Value));
				}
				FFileHelper::SaveStringArrayToFile(Lines, *FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("TuneBenchNearest.txt")));
			}
			UE_LOG(LogTuneBench, Display, TEXT("picture %d at %.1f s, camera %s, waited %.1f s"), Point, Points[Point], *Where.ToCompactString(), Waited);
			// Names of everything near the camera that is not plain scenery, to tell what is in the picture.
			for (TActorIterator<AActor> It(GetWorld()); It; ++It)
			{
				const double Distance = FVector::Dist(It->GetActorLocation(), Where);
				if (Distance < 3000.0 && !It->IsA<AStaticMeshActor>())
				{
					UE_LOG(LogTuneBench, Display, TEXT("  near %.0f cm: %s (%s)"), Distance, *It->GetName(), *It->GetClass()->GetName());
				}
				else if (Distance < 1200.0)
				{
					const UStaticMeshComponent* Mesh = CastChecked<AStaticMeshActor>(*It)->GetStaticMeshComponent();
					UE_LOG(LogTuneBench, Display, TEXT("  mesh %.0f cm: %s"), Distance, Mesh && Mesh->GetStaticMesh() ? *Mesh->GetStaticMesh()->GetPathName() : TEXT("-"));
				}
			}
			ShotFrames = 0;
			return;
		}
	}

	// Every visited spot stays a loading source for the rest of the run. Without that the world
	// drops and reloads parts as the camera moves, and each reload makes the physics scene rebuild
	// its lookup structure in one frame - a stall of several seconds in the packaged build.
	if (const APlayerController* Controller = GetWorld()->GetFirstPlayerController())
	{
		if (Controller->PlayerCameraManager)
		{
			Anchors.Add(Controller->PlayerCameraManager->GetCameraLocation());
		}
	}
	// The logo is turned towards the spot where the measured part ends, because the run closes
	// with the camera turning to it.
	if (Survey == 0 && Point == EndPoint)
	{
		AimStones();
	}

	if (++Point < Points.Num())
	{
		Jump(Points[Point]);
		Enter(EPhase::Visit);
		return;
	}

	if (Survey > 0)
	{
		Phase = EPhase::Done;
		// List of what the route actually needed, to compare against what the package ships.
		FFileHelper::SaveStringArrayToFile(Used.Array(), *FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("TuneBenchUsed.txt")));
		Write(TEXT("{\n  \"ok\": true,\n  \"survey\": true\n}\n"));
		FPlatformMisc::RequestExit(false);
		return;
	}

	UE_LOG(LogTuneBench, Display, TEXT("route loaded, back to the first frame"));
	Jump(Start);
	Enter(EPhase::Settle);
	FadeCamera(1.0f, 0.0f, 1.5f);
}

void UTuneBenchSubsystem::FadeCamera(float From, float To, float Time)
{
	if (const APlayerController* Controller = GetWorld()->GetFirstPlayerController())
	{
		if (Controller->PlayerCameraManager)
		{
			Controller->PlayerCameraManager->StartCameraFade(From, To, Time, FLinearColor::Black, false, true);
		}
	}
}

void UTuneBenchSubsystem::ShowOverlay()
{
	if (!GEngine || !GEngine->GameViewport)
	{
		return;
	}
	TWeakObjectPtr<UTuneBenchSubsystem> Self(this);
	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");

	Overlay = SNew(SOverlay)
		// Black cover with progress while the route is being loaded.
		+ SOverlay::Slot()
		[
			SNew(SBorder)
			.BorderImage(White)
			.BorderBackgroundColor(FLinearColor::Black)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			.Visibility_Lambda([Self]()
			{
				return Self.IsValid() && Self->Phase == EPhase::Visit ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
			})
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 26))
				.ColorAndOpacity(FLinearColor::White)
				.Justification(ETextJustify::Center)
				.Text_Lambda([Self]()
				{
					const int32 Done = Self.IsValid() && Self->Points.Num() > 0 ? 100 * Self->Point / Self->Points.Num() : 0;
					return FText::FromString(FString::Printf(TEXT("TUNEMARK\nLOADING  %d%%"), Done));
				})
			]
		]
		// Live numbers along the bottom edge during the measured part.
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Bottom)
		.Padding(0.0f, 0.0f, 0.0f, 28.0f)
		[
			SNew(SBorder)
			.BorderImage(White)
			.BorderBackgroundColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.6f))
			.Padding(FMargin(26.0f, 10.0f))
			.Visibility_Lambda([Self]()
			{
				const bool bShown = Self.IsValid() && (Self->Phase == EPhase::Measure || Self->Phase == EPhase::Outro || Self->Phase == EPhase::Fade) && !Self->Bar.IsEmpty();
				return bShown ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
			})
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 18))
				.ColorAndOpacity(FLinearColor::White)
				.Text_Lambda([Self]()
				{
					return Self.IsValid() ? FText::FromString(Self->Bar) : FText::GetEmpty();
				})
			]
		];
	GEngine->GameViewport->AddViewportWidgetContent(Overlay.ToSharedRef(), 1000);
}

void UTuneBenchSubsystem::UpdateBar(double Now)
{
	++BarFrames;
	const double Span = Now - BarTime;
	if (Span < 0.5 || Frames.Num() < 10)
	{
		return;
	}
	const FStats Stats = Measure(Frames);
	Bar = FString::Printf(TEXT("FPS  %3.0f      AVG  %.1f      1%% LOW  %.1f      SCORE  %d      TIME  %2.0f / %.0f s"),
		BarFrames / Span, Stats.Average, Stats.Low1, Stats.Score, FMath::Min(Now - RunStart, Seconds), Seconds);
	BarTime = Now;
	BarFrames = 0;
}

void UTuneBenchSubsystem::Tidy(ULevel* Level, UWorld* World)
{
	if (!Level || World != GetWorld())
	{
		return;
	}
	// The sample level carries help texts and road signs along the route. They are props of
	// the demo, not of the landscape, so a benchmark run leaves them out.
	TArray<UStaticMeshComponent*> Balls;
	for (AActor* Actor : Level->Actors)
	{
		if (!Actor)
		{
			continue;
		}
		Actor->ForEachComponent<UPrimitiveComponent>(false, [&Balls](UPrimitiveComponent* Component)
		{
			bool bHide = Component->IsA<UTextRenderComponent>();
			if (UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(Component))
			{
				const FString Path = Mesh->GetStaticMesh() ? Mesh->GetStaticMesh()->GetPathName() : FString();
				bHide = Path.StartsWith(TEXT("/Game/Custom/OffroadSigns/"));
				if (Path.StartsWith(TEXT("/Engine/EngineMeshes/SM_MatPreviewMesh")))
				{
					Balls.Add(Mesh);
				}
			}
			if (bHide)
			{
				Component->SetHiddenInGame(true);
			}
		});
	}
	// Replaced after the walk above: adding a component while an actor's components are being listed is not allowed.
	for (UStaticMeshComponent* Ball : Balls)
	{
		PlaceStone(Ball);
	}
}

void UTuneBenchSubsystem::PlaceStone(UStaticMeshComponent* Mesh)
{
	if (!Boulder)
	{
		Mesh->SetHiddenInGame(true);
		return;
	}
	// One of the level's own boulders takes the place and the size of the demo's preview ball,
	// with its own material, so it looks like the rocks around it.
	const FBoxSphereBounds Old = Mesh->Bounds;
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->EmptyOverrideMaterials();
	Mesh->SetStaticMesh(Boulder);
	Mesh->UpdateBounds();
	const double Ratio = RockScale * Old.SphereRadius / FMath::Max(Mesh->Bounds.SphereRadius, 1.0);
	Mesh->SetWorldScale3D(Mesh->GetComponentScale() * Ratio);
	Mesh->UpdateBounds();
	FVector Shift = Old.Origin - Mesh->Bounds.Origin;
	Shift.Z = (Old.Origin.Z - Old.BoxExtent.Z) - (Mesh->Bounds.Origin.Z - Mesh->Bounds.BoxExtent.Z) - RockSink;
	Mesh->AddWorldOffset(Shift);
	Mesh->UpdateBounds();

	FStone Stone;
	Stone.Mesh = Mesh;
	Stones.Add(Stone);
	UE_LOG(LogTuneBench, Display, TEXT("boulder placed at %s, radius %.0f cm"), *Mesh->Bounds.Origin.ToCompactString(), Mesh->Bounds.SphereRadius);
}

void UTuneBenchSubsystem::AimStones()
{
	const APlayerController* Controller = GetWorld()->GetFirstPlayerController();
	if (!LogoDecal || !Controller || !Controller->PlayerCameraManager)
	{
		return;
	}
	const FVector Camera = Controller->PlayerCameraManager->GetCameraLocation();
	for (FStone& Stone : Stones)
	{
		UStaticMeshComponent* Mesh = Stone.Mesh.Get();
		if (!Mesh)
		{
			continue;
		}
		const FVector Center = Mesh->Bounds.Origin;
		const double Radius = Mesh->Bounds.SphereRadius;

		// The logo is laid on the face of the rock the camera looks at, and follows its surface.
		const FVector Towards = (Center - Camera).GetSafeNormal();
		FVector Surface = Center - Towards * Radius * 0.7;
		FVector Out = -Towards;
		FHitResult Hit;
		FCollisionQueryParams Query(FName(TEXT("TuneBenchLogo")), true);
		if (Mesh->LineTraceComponent(Hit, Camera, Center, Query))
		{
			Surface = Hit.ImpactPoint;
			// Lean towards the face of the rock, so the logo lies on it instead of cutting across a corner.
			Out = (Out * 0.4 + Hit.ImpactNormal * 0.6).GetSafeNormal();
		}
		Stone.LogoAt = Surface;
		Stone.ViewFrom = -Towards;
		Stone.Distance = FVector::Dist(Camera, Surface);
		FRotator Facing = Out.Rotation();
		Facing.Roll = -90.0 + RockYaw;
		const double Half = Radius * RockLogoSize;
		const FVector Size(Radius * 0.3, Half, Half);
		if (UDecalComponent* Decal = Stone.Decal.Get())
		{
			Decal->SetWorldLocationAndRotation(Surface, Facing);
		}
		else if (UDecalComponent* Made = UGameplayStatics::SpawnDecalAtLocation(GetWorld(), LogoDecal, Size, Surface, Facing))
		{
			Made->SetFadeScreenSize(0.0f);
			Stone.Decal = Made;
		}
	}
}

bool UTuneBenchSubsystem::GetStreamingSources(TArray<FWorldPartitionStreamingSource>& StreamingSources) const
{
	for (int32 Index = 0; Index < Anchors.Num(); ++Index)
	{
		StreamingSources.Emplace(FName(TEXT("TuneBenchRoute"), Index + 1), Anchors[Index], FRotator::ZeroRotator,
			EStreamingSourceTargetState::Activated, false, EStreamingSourcePriority::Default, false);
	}
	return Anchors.Num() > 0;
}

bool UTuneBenchSubsystem::StartOutro()
{
	// The run closes on the boulder with the logo: the camera leaves the route, turns to the
	// logo and moves up to it. Only when the boulder is close to where the route ends.
	APlayerController* Controller = GetWorld()->GetFirstPlayerController();
	if (!Controller || !Controller->PlayerCameraManager)
	{
		return false;
	}
	const FVector Camera = Controller->PlayerCameraManager->GetCameraLocation();
	const FStone* Chosen = nullptr;
	for (const FStone& Stone : Stones)
	{
		if (Stone.Decal.IsValid() && FVector::Dist(Camera, Stone.LogoAt) < 3000.0
			&& (!Chosen || FVector::Dist(Camera, Stone.LogoAt) < FVector::Dist(Camera, Chosen->LogoAt)))
		{
			Chosen = &Stone;
		}
	}
	if (!Chosen)
	{
		return false;
	}
	// The closing view is taken from the direction the logo was laid out for, at a distance
	// from which it fills a good part of the picture.
	AActor* View = Controller->GetViewTarget();
	if (!View || !View->GetRootComponent())
	{
		return false;
	}
	// The sequence owns the view and does not let another camera take over, so its own camera is
	// the one that gets moved. Paused, the sequence no longer writes to it.
	Player->Pause();
	View->GetRootComponent()->SetMobility(EComponentMobility::Movable);
	OutroActor = View;
	OutroFromAt = View->GetActorLocation();
	OutroFromLook = View->GetActorQuat();
	OutroToAt = Chosen->LogoAt + Chosen->ViewFrom * OutroDistance;
	OutroToLook = (Chosen->LogoAt - OutroToAt).ToOrientationQuat();
	UE_LOG(LogTuneBench, Display, TEXT("closing view from %s, %.0f cm from the logo, camera was %.0f cm away"),
		*OutroToAt.ToCompactString(), OutroDistance, FVector::Dist(OutroFromAt, Chosen->LogoAt));
	return true;
}

void UTuneBenchSubsystem::TickOutro(double Now)
{
	const double Passed = Now - PhaseStart;
	if (AActor* View = OutroActor.Get())
	{
		// Ease in and out, so the camera neither jerks away from the route nor stops dead.
		const double Linear = FMath::Clamp(Passed / OutroTurnTime, 0.0, 1.0);
		const double Smooth = Linear * Linear * (3.0 - 2.0 * Linear);
		View->SetActorLocationAndRotation(FMath::Lerp(OutroFromAt, OutroToAt, Smooth), FQuat::Slerp(OutroFromLook, OutroToLook, Smooth));
	}
	if (Passed >= OutroTurnTime + OutroHoldTime)
	{
		FadeCamera(0.0f, 1.0f, static_cast<float>(FadeTime));
		Enter(EPhase::Fade);
	}
}

void UTuneBenchSubsystem::Deinitialize()
{
	if (UWorldPartitionSubsystem* Partition = GetWorld() ? GetWorld()->GetSubsystem<UWorldPartitionSubsystem>() : nullptr)
	{
		Partition->UnregisterStreamingSourceProvider(this);
	}
	FWorldDelegates::LevelAddedToWorld.Remove(TidyHandle);
	if (Overlay.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(Overlay.ToSharedRef());
	}
	Overlay.Reset();
	Super::Deinitialize();
}

void UTuneBenchSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	const double Now = FPlatformTime::Seconds();
	++PhaseFrames;


	// Check pictures of a run, overlay included. They cost time, so they are for testing only.
	if (ShotEvery > 0.0 && (Phase == EPhase::Measure || Phase == EPhase::Outro || Phase == EPhase::Fade) && Now >= NextShot
		&& GEngine->GameViewport && GEngine->GameViewport->Viewport && GEngine->GameViewport->Viewport->GetSizeXY().X >= 64)
	{
		const FString File = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("TuneBenchRun"),
			FString::Printf(TEXT("%05.1fs.png"), Now - RunStart));
		FScreenshotRequest::RequestScreenshot(File, true, false);
		NextShot = Now + ShotEvery;
	}

	// Remember the last long frame: measuring does not start while the engine is still catching up.
	if (PreviousTick > 0.0 && Now - PreviousTick > 0.25)
	{
		LastStall = Now;
	}
	PreviousTick = Now;

	if (Phase == EPhase::Visit)
	{
		TickVisit(Now);
	}
	else if (Phase == EPhase::Settle)
	{
		const double Waited = Now - PhaseStart;
		// Loading the route leaves work behind that lands a little later, the rebuild of the
		// physics lookup structure above all. The wait ends once frames have been even for a while.
		const bool bCalm = Now - LastStall >= CalmTime;
		if (Waited >= MaxSettle || (Waited >= SettleTime && bCalm && SceneReady()))
		{
			UE_LOG(LogTuneBench, Display, TEXT("settled after %.1f s"), Waited);
			UE_LOG(LogTuneBench, Display, TEXT("measuring"));
			Player->Play();
			RunStart = Now;
			LastFrame = Now;
			BarTime = Now;
			BarFrames = 0;
			Phase = EPhase::Measure;
		}
	}
	else if (Phase == EPhase::Measure)
	{
		Frames.Add(static_cast<float>(Now - LastFrame));
		LastFrame = Now;
		UpdateBar(Now);
		if (bSeen && Now >= NextSeen)
		{
			SampleSeen();
			NextSeen = Now + 0.25;
		}
		if (Now - RunStart >= Seconds)
		{
			Finish();
		}
	}
	else if (Phase == EPhase::Outro)
	{
		TickOutro(Now);
	}
	else if (Phase == EPhase::Fade)
	{
		// The sequence still places its camera every frame, so the closing view is held in place
		// while the picture dims.
		if (AActor* View = OutroActor.Get())
		{
			View->SetActorLocationAndRotation(OutroToAt, OutroToLook);
		}
		// The result is already saved; the picture only dims before the window closes.
		if (Now - PhaseStart >= FadeTime + 0.4)
		{
			Phase = EPhase::Done;
			FPlatformMisc::RequestExit(false);
		}
	}
}

void UTuneBenchSubsystem::Finish()
{
	Phase = EPhase::Done;
	if (bSeen)
	{
		WriteSeen();
	}
	if (Frames.Num() < 10)
	{
		Fail(TEXT("too few frames measured"));
		return;
	}

	const FStats Stats = Measure(Frames);
	const double Total = Stats.Total;
	const double Average = Stats.Average;
	const double Low1 = Stats.Low1;
	const double Low01 = Stats.Low01;
	const double Worst = Stats.Worst;
	const double Best = Stats.Best;
	const int32 Score = Stats.Score;
	Bar = FString::Printf(TEXT("SCORE  %d      AVG  %.1f FPS      1%% LOW  %.1f FPS"), Score, Average, Low1);

	FIntPoint Size(0, 0);
	if (GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport)
	{
		Size = GEngine->GameViewport->Viewport->GetSizeXY();
	}

	FString Json = TEXT("{\n");
	Json += TEXT("  \"ok\": true,\n");
	Json += FString::Printf(TEXT("  \"score\": %d,\n"), Score);
	Json += FString::Printf(TEXT("  \"fps_avg\": %.2f,\n"), Average);
	Json += FString::Printf(TEXT("  \"fps_low_1\": %.2f,\n"), Low1);
	Json += FString::Printf(TEXT("  \"fps_low_01\": %.2f,\n"), Low01);
	Json += FString::Printf(TEXT("  \"frame_ms_best\": %.3f,\n"), Best);
	Json += FString::Printf(TEXT("  \"frame_ms_worst\": %.3f,\n"), Worst);
	// Every frame longer than a quarter of a second, with the moment of the run it fell in,
	// so a stall can be told apart from a slow stretch.
	{
		FString Stalls;
		double Moment = 0.0;
		for (const float Frame : Frames)
		{
			if (Frame > 0.25f && Stalls.Len() < 2000)
			{
				Stalls += FString::Printf(TEXT("%s[%.2f, %.0f]"), Stalls.IsEmpty() ? TEXT("") : TEXT(", "), Moment, Frame * 1000.0f);
			}
			Moment += Frame;
		}
		Json += FString::Printf(TEXT("  \"stalls_at_s_ms\": [%s],\n"), *Stalls);
	}
	Json += FString::Printf(TEXT("  \"frames\": %d,\n"), Frames.Num());
	Json += FString::Printf(TEXT("  \"seconds\": %.2f,\n"), Total);
	Json += FString::Printf(TEXT("  \"width\": %d,\n"), Size.X);
	Json += FString::Printf(TEXT("  \"height\": %d,\n"), Size.Y);
	Json += FString::Printf(TEXT("  \"scale\": %d,\n"), Scale);
	Json += FString::Printf(TEXT("  \"quality\": %d,\n"), Quality);
	Json += FString::Printf(TEXT("  \"ray_tracing\": %s,\n"), bRayTracing ? TEXT("true") : TEXT("false"));
	Json += FString::Printf(TEXT("  \"ray_tracing_supported\": %s,\n"), bRayTracingSupported ? TEXT("true") : TEXT("false"));
	Json += FString::Printf(TEXT("  \"reflex\": \"%s\",\n"), *ReflexRan);
	Json += FString::Printf(TEXT("  \"reflex_available\": %s,\n"), bReflexAvailable ? TEXT("true") : TEXT("false"));
	Json += FString::Printf(TEXT("  \"dlss\": %s,\n"), bDLSS ? TEXT("true") : TEXT("false"));
	Json += FString::Printf(TEXT("  \"dlss_supported\": %s,\n"), bDLSSSupported ? TEXT("true") : TEXT("false"));
	Json += FString::Printf(TEXT("  \"gpu\": \"%s\",\n"), *Escape(GRHIAdapterName));
	Json += FString::Printf(TEXT("  \"build\": \"%s\",\n"), LexToString(FApp::GetBuildConfiguration()));
	Json += FString::Printf(TEXT("  \"engine\": \"%s\",\n"), *Escape(FEngineVersion::Current().ToString(EVersionComponent::Patch)));
	Json += FString::Printf(TEXT("  \"benchmark\": \"%s\"\n"), BenchmarkVersion);
	Json += TEXT("}\n");
	Write(Json);

	UE_LOG(LogTuneBench, Display, TEXT("score %d, average %.1f fps, 1%% low %.1f fps, %d frames"), Score, Average, Low1, Frames.Num());
	if (StartOutro())
	{
		Enter(EPhase::Outro);
		return;
	}
	FadeCamera(0.0f, 1.0f, static_cast<float>(FadeTime));
	Enter(EPhase::Fade);
}

void UTuneBenchSubsystem::Fail(const FString& Reason)
{
	Phase = EPhase::Done;
	UE_LOG(LogTuneBench, Error, TEXT("%s"), *Reason);
	Write(FString::Printf(TEXT("{\n  \"ok\": false,\n  \"error\": \"%s\"\n}\n"), *Escape(Reason)));
	FPlatformMisc::RequestExit(false);
}

void UTuneBenchSubsystem::Write(const FString& Json) const
{
	FFileHelper::SaveStringToFile(Json, *OutFile, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

void UTuneBenchSubsystem::SampleSeen()
{
	// Once a second during a run: which mesh components the camera has just drawn, and how
	// close each one is. Summed up per actor and per asset, it tells what the route never shows.
	const APlayerController* Controller = GetWorld()->GetFirstPlayerController();
	if (!Controller || !Controller->PlayerCameraManager)
	{
		return;
	}
	const FVector Camera = Controller->PlayerCameraManager->GetCameraLocation();
	// The engine keeps no per-object record of what was drawn for Nanite meshes, so the test is
	// geometric: is the object's bounding sphere inside the cone the camera looks through.
	const FVector Forward = Controller->PlayerCameraManager->GetCameraRotation().Vector();
	const double HalfWide = FMath::DegreesToRadians(Controller->PlayerCameraManager->GetFOVAngle() * 0.5);
	const double HalfCone = FMath::Atan(FMath::Tan(HalfWide) * FMath::Sqrt(1.0 + FMath::Square(9.0 / 16.0)));
	for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
	{
		if (It->GetWorld() != GetWorld() || !It->IsRegistered() || !It->GetStaticMesh() || !It->GetOwner())
		{
			continue;
		}
		const FVector To = It->Bounds.Origin - Camera;
		const double Far = To.Size();
		const double Radius = It->Bounds.SphereRadius;
		const bool bDrawn = Far <= Radius || FMath::Acos(FMath::Clamp(FVector::DotProduct(To / Far, Forward), -1.0, 1.0)) <= HalfCone + FMath::Asin(FMath::Min(1.0, Radius / Far));
		const float Gap = FMath::Max(0.0, FVector::Dist(It->Bounds.Origin, Camera) - It->Bounds.SphereRadius);

		FSeen& Actor = SeenActors.FindOrAdd(It->GetOwner()->GetPathName());
		Actor.bDrawn |= bDrawn;
		Actor.Nearest = FMath::Min(Actor.Nearest, Gap);
		Actor.Where = It->Bounds.Origin;

		TArray<FString>* Assets = AssetsOf.Find(*It);
		if (!Assets)
		{
			Assets = &AssetsOf.Add(*It);
			Assets->Add(It->GetStaticMesh()->GetPackage()->GetName());
			TArray<UMaterialInterface*> Materials;
			It->GetUsedMaterials(Materials);
			for (const UMaterialInterface* Material : Materials)
			{
				if (!Material)
				{
					continue;
				}
				TArray<UTexture*> Textures;
				Material->GetUsedTextures(Textures);
				for (const UTexture* Texture : Textures)
				{
					if (Texture)
					{
						Assets->AddUnique(Texture->GetPackage()->GetName());
					}
				}
			}
		}
		for (const FString& Name : *Assets)
		{
			FSeen& Asset = SeenAssets.FindOrAdd(Name);
			Asset.bDrawn |= bDrawn;
			Asset.Nearest = FMath::Min(Asset.Nearest, Gap);
		}
	}
}

void UTuneBenchSubsystem::WriteSeen() const
{
	TArray<FString> Lines;
	for (const TPair<FString, FSeen>& Pair : SeenAssets)
	{
		Lines.Add(FString::Printf(TEXT("%s|%d|%.0f"), *Pair.Key, Pair.Value.bDrawn ? 1 : 0, Pair.Value.Nearest));
	}
	FFileHelper::SaveStringArrayToFile(Lines, *FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("TuneBenchSeenAssets.txt")));
	Lines.Reset();
	for (const TPair<FString, FSeen>& Pair : SeenActors)
	{
		Lines.Add(FString::Printf(TEXT("%s|%d|%.0f|%.0f|%.0f|%.0f"), *Pair.Key, Pair.Value.bDrawn ? 1 : 0, Pair.Value.Nearest,
			Pair.Value.Where.X, Pair.Value.Where.Y, Pair.Value.Where.Z));
	}
	FFileHelper::SaveStringArrayToFile(Lines, *FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("TuneBenchSeenActors.txt")));
}
