# TuneMark

[English](README.md)

45-sekundowy benchmark grafiki do programu [Tune Center](https://github.com/Atimaniac/tune-center). Kamera leci stałą trasą przez gęsty wąwóz w dżungli, program mierzy czasy klatek, a przebieg kończy się wynikiem punktowym.

Scena jest renderowana w Unreal Engine 5.8 na DirectX 12, z geometrią Nanite i oświetleniem Lumen korzystającym ze sprzętowego ray tracingu.

## Pobieranie

Benchmark zajmuje około 7,8 GB. Wydanie na GitHub nie przyjmuje tak dużego pliku, dlatego paczka jest podzielona na pięć części. Pobierz wszystkie pięć z [najnowszego wydania](../../releases/latest) razem z manifestem `tunemark.json`.

Sklej części i rozpakuj. Oba polecenia są wbudowane w Windows:

```bat
copy /b TuneMark-1.3.tar.001+TuneMark-1.3.tar.002+TuneMark-1.3.tar.003+TuneMark-1.3.tar.004+TuneMark-1.3.tar.005 TuneMark-1.3.tar
mkdir TuneMark
tar -xf TuneMark-1.3.tar -C TuneMark
```

W trakcie rozpakowywania potrzeba około 16 GB wolnego miejsca, potem 8 GB. Manifest zawiera rozmiar i sumę SHA-256 każdej części oraz sklejonego archiwum, jeśli chcesz sprawdzić pobrane pliki.

## Uruchamianie

Uruchom `TuneMark.exe`. Przebieg trwa około 80 sekund:

1. ekran ładowania, w czasie którego trasa trafia do pamięci,
2. 45 sekund pomiaru, z bieżącymi liczbami przy dolnej krawędzi,
3. ujęcie końcowe z wynikiem, po czym obraz się wygasza i program się zamyka.

Pierwszy przebieg po instalacji i po aktualizacji sterownika grafiki jest wolniejszy, bo sterownik kompiluje w nim shadery. Uruchom benchmark dwa razy i weź drugi wynik.

## Wynik

Wynik jest zapisywany jako JSON, domyślnie w `%LOCALAPPDATA%\TuneMark\Saved\TuneMark.json`.

| Pole | Znaczenie |
|---|---|
| `score` | (0,75 × średni FPS + 0,25 × 1% low FPS) × 100 |
| `fps_avg` | średnia liczba klatek na sekundę z 45 sekund pomiaru |
| `fps_low_1`, `fps_low_01` | liczba klatek na sekundę dla najwolniejszego 1% i 0,1% klatek |
| `frame_ms_best`, `frame_ms_worst` | najkrótsza i najdłuższa klatka |
| `stalls_at_s_ms` | każda klatka dłuższa niż 0,25 s wraz z sekundą przebiegu, w której wystąpiła |
| `width`, `height`, `scale`, `quality` | ustawienia użyte w przebiegu |
| `ray_tracing` | czy oświetlenie faktycznie korzystało ze sprzętowego ray tracingu w tym przebiegu |
| `ray_tracing_supported` | czy sprzętowy ray tracing jest dostępny na tym komputerze |
| `reflex` | NVIDIA Reflex w tym przebiegu: `off`, `markers`, `on` albo `boost` (to, co faktycznie działało, a nie to, o co poproszono) |
| `reflex_available` | czy NVIDIA Reflex jest dostępny na tym komputerze |
| `dlss`, `dlss_supported` | czy w tym przebiegu działał NVIDIA DLSS i czy jest dostępny na tym komputerze |
| `gpu` | nazwa karty graficznej |
| `benchmark` | wersja TuneMark, która wygenerowała wynik |

Najwolniejszy 1% klatek stanowi ćwierć wyniku, więc przebieg z przycięciami dostaje mniej punktów niż płynny o tej samej średniej.

## Ray tracing

Domyślnie oświetlenie korzysta ze sprzętowego ray tracingu. Na karcie lub sterowniku bez niego TuneMark sam przechodzi na oświetlenie programowe i oznacza wynik polem `ray_tracing: false`. Argument `-TCBenchRT=0` wymusza oświetlenie programowe na dowolnej karcie.

To dwa różne obciążenia i ich wyników nie wolno ze sobą porównywać. Oświetlenie programowe nie jest tym lżejszym: na GeForce RTX 5070 daje około 2650 punktów wobec około 3650 z ray tracingiem.

## Biblioteki NVIDIA

Paczka zawiera biblioteki NVIDIA DLSS i Streamline (© NVIDIA Corporation), rozpowszechniane na licencji NVIDIA RTX SDK. Są używane tylko wtedy, gdy przebieg prosi o DLSS albo Reflex.

## Opcje

| Argument | Działanie | Domyślnie |
|---|---|---|
| `-TuneCenterResult=<plik>` | miejsce zapisu wyniku | jak wyżej |
| `-TCBenchRT=<0\|1>` | sprzętowy ray tracing oświetlenia | 1 |
| `-TCBenchReflex=<0\|1\|2>` | NVIDIA Reflex: 0 wysyła same znaczniki opóźnienia, 1 włącza tryb niskiego opóźnienia, 2 dodaje boost | brak: bez Reflex i bez znaczników |
| `-TCBenchDLSS=<0\|1>` | NVIDIA DLSS zamiast wygładzania i skalowania silnika; rozdzielczość renderowania dalej ustawia `-TCBenchScale` (100 to DLAA, 67 tryb Quality, 50 Performance) | 0 |
| `-TCBenchQuality=<0..4>` | poziom jakości, 3 to Epic | 3 |
| `-TCBenchScale=<procent>` | rozdzielczość renderowania jako procent okna | 100 |
| `-ResX=<n> -ResY=<n>` | rozdzielczość | rozdzielczość pulpitu |
| `-windowed` | uruchomienie w oknie | pełny ekran |

Wyniki są porównywalne tylko między przebiegami z tymi samymi ustawieniami.

## Kod źródłowy

Kod napisany dla TuneMark jest w [`source/`](source/), a kroki budowania w [`source/BUILDING.md`](source/BUILDING.md) (po angielsku). Sama scena, w której działa, nie jest częścią tego repozytorium.

## Uwagi

- Benchmark powstał i był mierzony na karcie GeForce RTX 5070 z 12 GB pamięci. Działanie bez ray tracingu było sprawdzane tylko przez wyłączenie go w silniku, nie na karcie, która go nie ma.
- Paczka to gotowa wersja programu. Nie zawiera edytowalnego projektu ani zasobów źródłowych.

## Informacje prawne

TuneMark uses Unreal® Engine. Unreal® is a trademark or registered trademark of Epic Games, Inc. in the United States of America and elsewhere. Unreal® Engine, Copyright 1998 – 2026, Epic Games, Inc. All rights reserved.

Scena jest zbudowana z zasobów licencjonowanych przez Fab na licencji standardowej Fab. Stanowią one część tego benchmarku i nie wolno ich z niego wyodrębniać ani rozpowszechniać osobno.
