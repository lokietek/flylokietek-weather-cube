# FlyLokietek Weather Cube

Stacja pogodowa dla pilota motoparalotni (PPG) na taniej chińskiej kostce
„Smart Weather Clock" (ESP-12F + ST7789 240×240) z własnym firmware.
Odpowiada na pytanie: **czy jutro da się latać?**

Status: **potwierdzone na sprzęcie 24.12.2026** (v1.6.1).

![Ekran pogody](photos/screen-now.jpg)
![Prognoza na jutro z werdyktem](photos/screen-tomorrow.jpg)
![Słońce i księżyc](photos/screen-sun-moon.jpg)

## Ekrany

Zegar HH:MM:SS jest na górze każdego ekranu, ekrany rotują co 8 s:

1. **Teraz** — miasto, ikonka pogody (słońce, chmury, deszcz, burza, śnieg,
   mgła; po zachodzie słońca księżyc z prawdziwą fazą), temperatura
   i odczuwalna, wiatr stały w m/s z kierunkiem i strzałką, porywy.
2. **Jutro** — prognoza na następny dzień (południe, min/max, wiatr, porywy)
   z werdyktem PPG:
   - 🟢 **DA SIĘ LATAĆ!** — brak deszczu, wiatr stały do 3 m/s, porywy do 6 m/s
   - 🟡 **GRANICZNIE** — stały do 4,5 m/s, porywy do 9 m/s
   - 🔴 **ZA SILNY WIATR** / **DESZCZ – NIE LATAĆ**
3. **Słońce i księżyc** — wschód, zachód, oświetlenie i wiek księżyca.

Dane: OpenWeatherMap (bieżąca pogoda + prognoza 5-dniowa), odświeżanie
co 10 min, przygaszanie nocne 23:00–06:00.

## Sprzęt

Ta sama kostka co w projekcie
[FlyLokietek Counter](https://github.com/lokietek/flylokietek-counter) —
tam znajdziesz zdjęcia wnętrza i dokładną tabelę podłączenia wyświetlacza.
W skrócie: ESP-12F (ESP8266, 4 MB flash), ST7789 240×240:
CLK=GPIO14, MOSI=GPIO13, DC=GPIO0, RST=GPIO2, **CS na stałe do GND
(wymaga SPI mode 3)**, podświetlenie GPIO5 aktywne niskim poziomem.
USB-C służy tylko do zasilania (brak układu USB-UART w wersji ekonomicznej).

![Pinout modułu ESP-12F](photos/esp12f-pinout.png)

## Wgrywanie

> **Najpierw zrób pełny backup fabrycznego firmware!** Odczytaj cały flash
> (adres `0x0`, długość `0x400000`) i zachowaj prywatnie — backup zawiera
> hasło Wi-Fi i klucze API.

1. Podepnij przejściówkę USB-UART **3,3 V**: GND→GND, TXD→RXD, RXD→TXD.
   Kostkę zasilaj z jej USB-C, nie z przejściówki.
2. Zewrzyj **GPIO0 do GND** przed włączeniem zasilania (tryb programowania).
3. Wgraj `FlyLokietek-Weather-Cube-v1.6.1.bin` z Release web flasherem
   pod adres **`0x0`**.
4. Odłącz GPIO0 od GND i zrestartuj. Aktualizacje: OTA przez
   `http://<IP kostki>/update`.

## Konfiguracja

1. Po pierwszym starcie kostka tworzy sieć Wi-Fi **`FlyLokietek-Weather`**.
2. Połącz się z nią i otwórz **http://192.168.4.1** — wpisz SSID i hasło
   Wi-Fi, miasto (np. `Kolobrzeg,PL`; polskie znaki są automatycznie
   zamieniane na ASCII) oraz własny **klucz OpenWeatherMap API**
   (darmowy na openweathermap.org). Wszystko zapisuje się w EEPROM
   urządzenia — klucz nie występuje w kodzie.
3. Po restarcie kostka pokazuje swój adres IP; portal działa też pod tym
   adresem.

## Home Assistant

`http://<IP kostki>/api` zwraca JSON z bieżącą pogodą, fazą księżyca
i prognozą na jutro (w tym porywy, prawdopodobieństwo opadów, werdykt
`verdict` i flagę `flyable`) — do podpięcia jako sensory REST
w Home Assistancie (potwierdzone na żywo 24.12.2026).

## Kompilacja

Arduino (ESP8266 core 3.1.2), płytka **Generic ESP8266 Module**:

- Flash Size: **4MB (FS:2MB OTA:~1019KB)** (`eesz=4M2M`)
- CPU Frequency: 80 MHz, Crystal: 26 MHz
- Szkic: `flylokietek-weather-cube/flylokietek-weather-cube.ino`
  (+ `glcdfont.h`, czcionka 5×7 z Adafruit GFX, licencja BSD)

## Buzzer (opcjonalnie, wymaga lutowania)

W wersji ekonomicznej kostki buzzer, tranzystor i rezystor nie są
obsadzone, ale ścieżki są na PCB — buzzer jest sterowany z **GPIO12**
(zweryfikowane miernikiem i testem dźwięku 24.12.2026). Żeby go uruchomić,
dolutuj na puste pady:

- **rezystor 1 kΩ** (0805),
- **tranzystor NPN** w SOT-23 (np. S8050, MMBT2222A) **albo mały MOSFET**
  logic-level (np. AO3400),
- **buzzer** na napięcie zgodne z zasilaniem padów (sprawdź miernikiem
  pad „+” buzzera).

Firmware od v0.5.0 obsługuje buzzer: test dźwięku po starcie
(stałe napięcie + tony PWM 1/1,5/2 kHz, działa z buzzerem aktywnym
i pasywnym) oraz endpoint `http://<IP kostki>/beep` do powtórzenia testu.

![Płytka z dolutowanym rezystorem, tranzystorem i buzzerem](photos/pcb-buzzer.jpg)

## LED WS2812 i budzik (v1.6.1)

Pasek WS2812 jest sterowany z **GPIO4** (pady G/V/O na PCB; w wersji
ekonomicznej trzeba dolutować diody/pasek). Firmware obsługuje 8 diod:

- kolor werdyktu na jutro: zielony = da się latać, pomarańczowy =
  granicznie, czerwony = nie latać,
- jasność ustawiana suwakiem w portalu WWW (działa na żywo, zapisywana
  w EEPROM), test kolorów po starcie i przez `http://<IP kostki>/led`,
- **budzik** ustawiany w portalu (godzina + włącz/wyłącz): ekran
  „BUDZIK!”, melodia na buzzerze i miganie LED czerwony ↔ niebieski
  na 100% jasności; ikonka dzwoneczka przy zegarze, gdy budzik włączony,
- **tryb nocny**: LED-y wygaszone (opcjonalnie LED werdyktu działa
  też nocą — checkbox w portalu), ekran przygaszony (budzik dalej
  miga na 100%); przełączanie wg własnych godzin albo wschodu/zachodu
  słońca, osobna jasność podświetlenia na dzień i noc,
- **motyw**: grafitowy w dzień, czarny w nocy; opcja wysokiego
  kontrastu (czarne tło, napisy i ikonki w wybranym kolorze: biały,
  zielony, niebieski, czerwony, limonkowy, żółty),

![Wysoki kontrast: niebieski](photos/hc-blue.jpg)
![Wysoki kontrast: zielony](photos/hc-green.jpg)
![Wysoki kontrast: czerwony](photos/hc-red.jpg)
- **ikonki pogody** w delikatnym, liniowym stylu (bitmapy 72×72,
  wersje dzienne i nocne z księżycem),
- **data i dzień tygodnia** pod zegarem na pierwszym ekranie,
- **wykres wiatru na jutro** (opcja „szczegółowa prognoza na jutro”
  w portalu): słupki co 3 godziny, wiatr i porywy, linie 4,5 i 9 m/s,
- **tryb extra nocny** (opcja w portalu): w nocy tylko duży zegar
  z datą; krótkie wciśnięcie przycisku uruchamia **rozświetlenie** —
  białe diody 0→100% w 4 s, 2 s pełnej jasności, 0% w 4 s
  (korekcja gamma, bez piknięć),
- **opcje przewijania** ekranów pogodowych i krypto info w portalu,
- przycisk: przytrzymanie **3 s** przełącza pogoda ↔ krypto info,
  **5 s** pokazuje ekran z logo FlyLokietek (podwójne piknięcie),
  krótkie kliknięcie na logo wraca do pogody,
- drzemka **0** w portalu = brak funkcji drzemki,
- wejście w tryb krypto pobiera kursy od razu, powrót do pogody
  od razu odświeża pogodę,
- **praca bez przycisku**: opcja „przycisk GPIO16 podłączony"
  w portalu (odznaczona = GPIO16 ignorowane) oraz sterowanie z WWW:
  `/press` (klik), `/mode` (pogoda/krypto), `/logo`,
- **polskie znaki** na ekranie (ą ć ę ł ń ó ś ź ż), miasto w oryginale
  (np. KOŁOBRZEG), szybkie odświeżanie ekranów,
- **przycisk na GPIO16** (między 3,3 V a GPIO16, rezystor 10 kΩ
  z GPIO16 do GND; pin zweryfikowany jako wolny): podczas budzika
  drzemka (czas 1–60 min ustawiany w portalu; krótkie wciśnięcie),
  przytrzymanie 2 s podczas alarmu wyłącza go bez drzemki
  (następny alarm następnego dnia), poza budzikiem
  przełączanie ekranów,
- **ukryty tryb walutowy**: przytrzymanie przycisku dłużej niż 5 s
  włącza ekrany BTC, LTC (kursy $ i zmiana 24 h z Binance, odświeżanie
  co 30 s) oraz EUR/PLN i USD/PLN (kursy NBP, co godzinę); krótkie
  wciśnięcie przewija ekrany. Tryb jest wyłączny (bez rotacji
  pogodowej), wyjście też przytrzymaniem >5 s, a po restarcie kostka
  zawsze startuje w trybie pogodowym. Wysoki kontrast nie działa
  na te ekrany.

![BTC](photos/btc.jpg)
![LTC](photos/ltc.jpg)
![EUR/PLN](photos/eur.jpg)
![USD/PLN](photos/usd.jpg)

## Portal WWW

![Portal WWW](photos/portal.jpg)

## Plany

MQTT z auto-discovery do Home Assistanta.

## Autor i licencja

FlyLokietek — paramotoholik, motoparalotnia PPG.
Kod powstał przy pomocy AI (Muse); testy na sprzęcie i decyzje
projektowe: FlyLokietek.
YouTube / TikTok / Instagram: **@flylokietek**.

Licencja MIT — patrz [LICENSE](LICENSE).
