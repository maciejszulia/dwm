# dwm98: stan prac

Stan na 2026-12-31, godz. 01:18. Owner wstrzymał prace. Gałąź: `feat/win98`.
Działający dwm na laptopie jest bez zmian: kod z gałęzi `feat/win98` nie jest wdrożony.

## Cel

dwm z obsługą myszą jak w Windowsie 98, w ciemnych kolorach. Górny pasek, 18 pulpitów i kafelki zostają.

Decyzje ownera z 2026-12-31:

1. Rozbudowa obecnego dwm, bez drugiego programu do obsługi okien.
2. Okna swobodne jak w Windowsie. Win+T włącza kafelki, Win+F wraca do okien swobodnych.
3. Skróty z Windowsa 10 i domyślne skróty dwm.
4. Wygląd Windowsa 98 w ciemnych kolorach.

## Gotowe

- `win98.c`: ramki z przyciskami `_ □ ×`, dolny pasek ze Startem, oknami i pulpitami od 1 do 9, przyciąganie do krawędzi, minimalizacja, Alt+Tab, sam Win otwiera Start.
- `dwm.c`, `config.h`, `drw.c`: geometria z ramką, fokus po kliknięciu, skróty, stan okien po restarcie (`_DWM_WIN98`).
- Menu Start: `jgmenu` 4.6.0 zbudowany ze źródeł do `~/.local`. Konfiguracja leży w `~/.config/jgmenu`, kopia w katalogu `jgmenu/`.
- `tests/win98.sh`: 4 części (`mouse`, `keys`, `state`, `monitors`) na niewidocznym ekranie Xvfb.

## Szybkość

Miara: czas procesora dwm na 1 przełączenie pulpitu, 10 okien na każdym z 2 pulpitów, prawdziwy tekst statusu. Próg z planu: co najwyżej 1000 µs.

| Wersja | Wynik `[pomiar: /proc/PID/schedstat, 2026-12-31, 01:17]` |
|---|---|
| nowa | 890; 994; 1122 µs |
| stara | 1465; 1606 µs |

Nowa wersja jest szybsza od starej, ale 1 z 3 pomiarów przekracza próg. Inne programy obciążały laptop podczas pomiaru (load od 9 do 16). Powtórz pomiar przy load mniejszym niż 2.

## Testy końcowego kodu

Każdy test przeszedł `[pomiar: Xvfb, 2026-12-31, 01:17]`:

- `tests/win98.sh`: 4 części na zwykłej binarce;
- `tests/win98.sh`: 4 części na binarce z AddressSanitizer i UBSan (`ASAN_OPTIONS=detect_leaks=0:verify_asan_link_order=0`), bez błędów pamięci;
- `tests/layers.sh ~/src/dwm/dwm`: restart ze starej binarki na nową.

## Do zrobienia

Wykonaj każdy krok w tej kolejności:

1. Obejrzyj zrzuty z Xvfb: Chromium, Alt+Tab, kafelki, 2 monitory. Popraw wygląd. Dotąd obejrzane: ramki, dolny pasek, menu Start.
2. Dodaj do `~/.xinitrc` linię, która uruchamia `jgmenu` ukryty w tle.
3. Skopiuj `~/src/dwm/dwm` do `~/src/dwm/dwm.pre98`. Zapisz listę okien.
4. Scal `feat/win98` do lokalnej gałęzi `master`. Uruchom `make` w `~/src/dwm`.
5. Przeładuj dwm: `kill -HUP $(pgrep -x dwm)`, potem `xprop -root -f _DWM_WAKE 32c -set _DWM_WAKE 1`. Awaria dwm zamyka całą sesję X.
6. Naciśnij Win+F na każdym monitorze, bo zapisany układ to kafelki.
7. Sprawdź PID dwm i liczbę okien. Obie wartości MUSZĄ być takie same jak przed krokiem 5.
8. Popraw `~/.local/bin/okna-watchdog`, linia 25: `i<=9` na `i<=18`. Bez poprawki okna z warstw 1.1–9.1 nie wracają po restarcie.
9. Uzupełnij `~/sciagi/dwm-skroty.md`.
10. Scal gałąź `master` z GitHuba: ma 5 commitów (README, CI), których nie ma lokalna gałąź `master`.

Cofnięcie po kroku 5: przywróć `dwm.pre98` jako `dwm` i powtórz krok 5.
