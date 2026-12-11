#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "UObject/ObjectKey.h"
#include "WorldPartition/WorldPartitionStreamingSource.h"

#include "TuneBenchSubsystem.generated.h"

class ACameraActor;
class ALevelSequenceActor;
class UDecalComponent;
class ULevelSequencePlayer;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * Timed benchmark run. The packaged (Shipping) build always runs it; any other build
 * runs it only with -TCBench on the command line.
 *
 * A run has these parts:
 *   1. the route is visited point by point behind a loading screen, so the world, textures
 *      and shaders it needs are in memory, and stay there;
 *   2. the camera rests on the first frame until frames come evenly;
 *   3. the camera follows a stretch of a level sequence while frame times are measured;
 *   4. the camera turns to the boulder with the logo, holds the view, and the picture dims.
 *
 * Arguments:
 *   -TCBench                 turn the run on (not needed in the packaged build)
 *   -TuneCenterResult=<file> where the JSON result goes (default: Saved/TuneMark.json);
 *                            -TCBenchOut=<file> is the same thing
 *   -TCBenchSeconds=<n>      measured time, default 45
 *   -TCBenchStart=<n>        second of the sequence the run starts at, default 5
 *   -TCBenchEnd=<n>          second of the sequence the run ends at, default 46.5
 *   -TCBenchRT=<0|1>         hardware ray tracing for Lumen, default 1
 *   -TCBenchQuality=<0..4>   scalability level, default 3 (Epic)
 *   -TCBenchScale=<percent>  screen percentage, default 100
 *   -TCBenchSequence=<path>  camera sequence to replay
 *
 * For testing only:
 *   -TCBenchSurvey=<n>       no measuring: save n pictures spread over the sequence
 *   -TCBenchShots=<seconds>  save a picture of the run this often
 *   -TCBenchSeen             record which actors and assets the camera has in view
 *   -TCBenchRock...          placement of the boulder and its logo, see the fields below
 */
UCLASS()
class ELECTRICDREAMSSAMPLE_API UTuneBenchSubsystem : public UTickableWorldSubsystem, public IWorldPartitionStreamingSourceProvider
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	// IWorldPartitionStreamingSourceProvider
	virtual bool GetStreamingSources(TArray<FWorldPartitionStreamingSource>& StreamingSources) const override;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	enum class EPhase : uint8
	{
		Idle,
		Visit,
		Settle,
		Measure,
		Outro,
		Fade,
		Done
	};

	// The boulder that carries the logo.
	struct FStone
	{
		TWeakObjectPtr<UStaticMeshComponent> Mesh;
		TWeakObjectPtr<UDecalComponent> Decal;
		// Where the logo sits, and the direction it is meant to be looked at from.
		FVector LogoAt = FVector::ZeroVector;
		FVector ViewFrom = FVector::ForwardVector;
		double Distance = 0.0;
	};

	// What a run has in view: per actor and per asset, whether it ever was, and how near it came.
	struct FSeen
	{
		bool bDrawn = false;
		float Nearest = TNumericLimits<float>::Max();
		FVector Where = FVector::ZeroVector;
	};

	void Begin();
	void Finish();
	bool StartOutro();
	void TickOutro(double Now);
	void Jump(double SequenceTime);
	void Enter(EPhase Next);
	void TickVisit(double Now);
	bool SceneReady() const;
	void Fail(const FString& Reason);
	void Write(const FString& Json) const;
	void ShowOverlay();
	void UpdateBar(double Now);
	void FadeCamera(float From, float To, float Time);
	void Tidy(ULevel* Level, UWorld* World);
	void PlaceStone(UStaticMeshComponent* Mesh);
	void AimStones();
	void SampleSeen();
	void WriteSeen() const;

	UPROPERTY(Transient)
	TObjectPtr<ALevelSequenceActor> SequenceActor = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<ULevelSequencePlayer> Player = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> Boulder = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> LogoDecal = nullptr;


	EPhase Phase = EPhase::Idle;
	FString OutFile;
	FString SequencePath;
	double Seconds = 45.0;
	double Start = 5.0;
	// Second of the sequence the measured part ends at; the route between Start and End
	// is played over exactly Seconds.
	double End = 46.5;
	double PhaseStart = 0.0;
	double LastFrame = 0.0;
	double SequenceLength = 0.0;
	double RunStart = 0.0;
	// Time of the previous tick and of the last frame that took too long, in any phase.
	double PreviousTick = 0.0;
	double LastStall = 0.0;
	int32 PhaseFrames = 0;
	int32 Quality = 3;
	int32 Scale = 100;
	int32 Survey = 0;
	int32 Point = 0;
	// Index of the visited point where the measured part ends.
	int32 EndPoint = -1;
	int32 ShotFrames = -1;
	bool bRayTracing = true;
	// Whether hardware ray tracing is there at all on this machine in this run.
	bool bRayTracingSupported = false;
	// NVIDIA Reflex asked for with -TCBenchReflex (-1: not asked, 0: markers only, 1: on,
	// 2: on with boost), whether this machine has it, and what really ran.
	int32 Reflex = -1;
	bool bReflexAvailable = false;
	FString ReflexRan = TEXT("off");
	// NVIDIA DLSS asked for with -TCBenchDLSS=1, and whether this machine has it. After the
	// run starts bDLSS says what really ran.
	bool bDLSS = false;
	bool bDLSSSupported = false;
	bool bRange = false;
	TArray<double> Points;
	TArray<float> Frames;
	// Camera positions along the route; each one keeps the world around it loaded.
	TArray<FVector> Anchors;

	// Live numbers along the bottom edge.
	double BarTime = 0.0;
	int32 BarFrames = 0;
	FString Bar;
	TSharedPtr<class SWidget> Overlay;

	// The boulder with the logo. Tuning: extra turn of the logo in degrees, how deep the boulder
	// sits in cm, its size against the ball it replaces, the size of the logo against the boulder,
	// which of the level's seven mossy boulders is used, and how far from the logo the closing
	// view is taken, in cm.
	TArray<FStone> Stones;
	FDelegateHandle TidyHandle;
	double RockYaw = 0.0;
	double RockSink = 20.0;
	double RockScale = 1.0;
	double RockLogoSize = 0.4;
	int32 RockKind = 5;
	double OutroDistance = 420.0;
	// Closing move of the camera: the actor that is moved, and where from and where to.
	TWeakObjectPtr<AActor> OutroActor;
	FVector OutroFromAt = FVector::ZeroVector;
	FVector OutroToAt = FVector::ZeroVector;
	FQuat OutroFromLook = FQuat::Identity;
	FQuat OutroToLook = FQuat::Identity;

	// Testing aids.
	double ShotEvery = 0.0;
	double NextShot = 0.0;
	bool bSeen = false;
	double NextSeen = 0.0;
	TSet<FString> Used;
	TMap<FString, float> Nearest;
	TMap<FString, FSeen> SeenActors;
	TMap<FString, FSeen> SeenAssets;
	TMap<TObjectKey<UStaticMeshComponent>, TArray<FString>> AssetsOf;
};
