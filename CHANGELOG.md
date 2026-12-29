# Historia zmian / Changelog

## v1.9.0-test (BETA, 2026-12-29)
- Konfigurowalne progi wiatru w portalu: optymalny, graniczny
  i max (każdy: wiatr stały + porywy); nowy poziom werdyktu
  „RYZYKOWNIE” (pomarańczowy) między granicznym a max
- Deszcz bez zmian: jak pada, nie latamy
- Wersja testowa na osobnym branchu, main bez zmian

## v1.8.1 (2026-12-26)
- Portal WWW: wyrównane pola i suwaki, checkboxy w jednej
  kolumnie, mniejsze odstępy, „Noc od … do …” w jednej linii,
  checkbox budzika nad godziną
- Stopka portalu z numerem wersji i informacją o autorze
- Wysoki kontrast: cyjan zamiast limonkowego (był podobny
  do zielonego)

## v1.8.0 (2026-12-25)
- Alarm: tło ekranu miga czerwony/niebieski w rytm diod LED
- Strona aktualizacji OTA (/update) z dużymi klawiszami
  „Wybierz plik" i „Wgraj firmware" (obsługa telefonem);
  mechanizm wgrywania bez zmian (biblioteka)
- Księżyc ze zdjęcia z poprawną fazą (wcześniej po pełni
  rysował się odwrotnie); w wysokim kontraście faktura
  zabarwiona kolorem kontrastu
- Nowe słońce (jaskrawożółte, z promieniami) i zachód
  słońca (pomarańczowa tarcza z granulacją za horyzontem);
  w wysokim kontraście jednokolorowe
- Numer wersji na ekranie logo i ekranie startowym

## v1.7.0 (2026-12-25)
- Wykres wiatru: rozdzielenie dnia i nocy (jaśniejsze tło godzin
  dziennych, podpisy noc/dzień/noc)
- Wykres wiatru w wysokim kontraście: porywy przyciemnione do 40%
  koloru kontrastu, wiatr stały w pełnym kolorze
- Poprawka tła zegarka na ekranie wykresu
- Większy klawisz „Zapisz i restartuj" w portalu (obsługa telefonem)

## v1.6.1 (2026-12-25)
- Poprawka: prognoza na jutro mogła się nie wczytywać (za duża
  odpowiedź API przy 32 wpisach); pobieranie ograniczone do 16
  wpisów (48 h), jutro i wykres wiatru działają w całości

## v1.6.0 (2026-12-25)
- Praca bez przycisku: opcja „przycisk GPIO16 podłączony" w portalu
  (odznaczona = GPIO16 ignorowane, brak przypadkowych przełączeń)
- Sterowanie z WWW: /press (krótkie kliknięcie), /mode
  (pogoda/krypto info), /logo (ekran logo), linki w portalu

## v1.5.0 (2026-12-25)
- Data i dzień tygodnia pod zegarem na pierwszym ekranie
- Wykres wiatru na jutro (opcja „szczegółowa prognoza na jutro"
  w portalu): słupki co 3 h, wiatr i porywy, linie 4,5 i 9 m/s
- Tryb extra nocny (opcja w portalu): w nocy tylko duży zegar z datą
- Rozświetlenie: krótkie wciśnięcie w trybie extra nocnym rozjaśnia
  białe diody 0→100% w 4 s, 2 s pełnej jasności, gaszenie w 4 s
  (korekcja gamma, bez piknięć)
- Opcje przewijania ekranów pogodowych i krypto info w portalu
- Przycisk: przytrzymanie 3 s przełącza pogoda ↔ krypto info,
  5 s pokazuje ekran z logo FlyLokietek (podwójne piknięcie),
  krótkie kliknięcie na logo wraca do pogody
- Drzemka 0 w portalu = brak funkcji drzemki
- Wejście w tryb krypto pobiera kursy od razu, powrót do pogody
  od razu odświeża pogodę
- Zegar w trybie krypto ignoruje wysoki kontrast

## v1.4.0 (2026-12-25)
- Nowe ikonki pogody w delikatnym, liniowym stylu
  (bitmapy 72×72 zamiast rysowanych wektorowo)
- Wersje dzienne i nocne (księżyc z chmurką, deszcz/burza nocą)
- Kolory ikonek dobrane do pogody

## v1.3.0 (2026-12-24)
- Tryb krypto info: ekrany BTC, LTC, EUR/PLN, USD/PLN przewijane
  krótkim wciśnięciem przycisku, loga walut jako bitmapy
- Kursy BTC/LTC z Binance co 30 s, EUR/USD z NBP co godzinę
- Informacja o pomocy AI w README i nagłówku kodu

## v1.2.1 (2026-12-24)
- Opcja w portalu: LED werdyktu działa w trybie nocnym
- Alarm: krótkie wciśnięcie = drzemka, przytrzymanie 2 s = ALARM OFF
- Po drzemce/ALARM OFF diody gasną (wstrzymanie koloru werdyktu 30 min)
- Powrót do ekranu krypto po alarmie

## v1.2.0 (2026-12-24)
- Ukryty ekran BTC: przytrzymanie przycisku >5 s, złote logo,
  kurs BTC/USDT i zmiana 24 h z Binance
- Tryb wyłączny (bez rotacji pogodowej), po restarcie zawsze pogoda,
  wysoki kontrast nie działa w tym trybie

## v1.1.0 (2026-12-24)
- Wybór koloru wysokiego kontrastu w portalu
  (biały, zielony, niebieski, czerwony, limonkowy, żółty)

## v1.0.0 (2026-12-24)
- Pasek WS2812 (8 diod, GPIO4): kolor werdyktu, jasność w portalu
- Budzik: 5 serii melodii, miganie czerwony/niebieski 100%, test /alarm
- Przycisk GPIO16: drzemka i przełączanie ekranów
- Polskie znaki i nazwa miasta w oryginale (KOŁOBRZEG)
- Szybkie odświeżanie ekranów, motyw grafit dzień / czarny noc
- Tryb nocny wg godzin lub wschodu/zachodu słońca
- Jasność podświetlenia dzień/noc (gamma), wysoki kontrast
- Strzałka-grot wiatru, wiatr żółty / porywy pomarańczowe

## v0.9.0 (2026-12-24)
- Tryb nocny LED (gasną 23:00–06:00, budzik dalej 100%)
- Przycisk GPIO16: drzemka konfigurowalna w portalu,
  przełączanie ekranów

## v0.7.3 (2026-12-24)
- Obsługa WS2812 na GPIO4: kolor werdyktu, jasność z portalu
- Budzik w portalu (godzina + włączony), ekran „BUDZIK!",
  melodia i miganie LED czerwony/niebieski
- Ikonka dzwoneczka przy zegarze

## v0.5.0 (2026-12-24)
- Obsługa buzzera na GPIO12 (wymaga dolutowania rezystora 1 kΩ
  i tranzystora NPN lub małego MOSFET-a), test /beep

## v0.4.0 (2026-12-24)
- REST API /api rozszerzone o prognozę na jutro i werdykt
  (integracja z Home Assistantem)

## v0.3.2 (2026-12-24)
- Pierwsza publiczna wersja: ekrany Teraz / Jutro / Słońce i księżyc,
  zegar na górze każdego ekranu, werdykt „MOŻNA LATAĆ" dla PPG,
  portal WWW, OTA, OpenWeatherMap
