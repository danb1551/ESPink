# ESPink v3 a meteostanice s GDEM075F52

Technický přehled pro údržbu firmwaru. Stav k 11. prosinci 2026.

## Cílové zařízení a sestavení

Tento repozitář `remake` je samostatný firmware odvozený z projektu LaskaKit Živý obraz. Cílí na desku **LaskaKit ESPink v3 s ESP32-S3** a čtyřbarevný e‑ink **Good Display GDEM075F52**. ESPink sám měří, vykresluje obraz a provozuje nastavovací portál. Externě načítá předpověď a místní zprávy. Starší Pythonový server s editorem byl součástí dřívější varianty.

Uživatel uvádí baterii **8 000 mAh** a vnější vypínač jako jediný dostupný ovládací prvek. Firmware počítá s jednočlánkovou LiPo 3,7 V. Přesná revize PCB a fyzicky osazená kombinace čidel nejsou doložené. Pinout v této dokumentaci je pinout používaný profilem `ESPINK_V3`. [Dokumentace LaskaKit ESPink](https://github.com/LaskaKit/ESPink)

| Nastavení | Hodnota |
| --- | --- |
| Prostředí PlatformIO | `espink-v3` |
| Platforma | pioarduino `platform-espressif32` z GitHubu |
| Framework a jazyk | Arduino pro ESP32, C++17 |
| Identifikátor desky v PlatformIO | `esp32-s3-devkitc-1` |
| Paměťový režim | `qio_opi`, PSRAM `opi`, příznak `BOARD_HAS_PSRAM` |
| Sériová linka | Monitor 115 200 baud, nahrávání 460 800 baud |

Příkazy spusť z kořene tohoto repozitáře. Volba displeje je přímo v `src/main.cpp`. Při změně platformy nebo knihoven znovu ověř sestavení, protože konfigurace používá pohyblivou Git závislost. Přesné deklarace závislostí jsou v [platformio.ini](platformio.ini).

```sh
pio run -e espink-v3
pio run -e espink-v3 -t upload
pio device monitor -b 115200
```

## Zapojení podle firmwaru

| Funkce | Signál | GPIO ESP32-S3 |
| --- | --- | ---: |
| Displej SPI | SCK | 12 |
| Displej SPI | MOSI | 11 |
| Displej SPI | CS | 10 |
| Displej SPI | D/C | 48 |
| Displej | BUSY | 38 |
| Displej | RESET | 45 |
| Čidla I²C | SDA | 42 |
| Čidla I²C | SCL | 2 |
| Napájení displeje a periferií | `PIN_PWR`, aktivní HIGH | 47 |
| Měření baterie | `PIN_VBAT`, ADC | 9 |
| Interní vstup pro nastavení, pokud je vyveden | `PIN_BUTTON`, aktivní LOW, interní pull-up | 40 |

Displej používá SPI bez MISO. Piny jsou v [boards.hpp](include/boards.hpp) a inicializace sběrnice v [epdbus.hpp](lib/laskakit_epaper/src/epdbus.hpp). Hlavička obsahuje i větve pro jiné desky, ale sestavovací prostředí této verze je pouze `espink-v3`. U jiné revize ověř schéma a pořadí pinů. [Schémata ESPink](https://github.com/LaskaKit/ESPink/tree/main/HW) · [Přehled pinů ESPink v3](https://chiptron.cz/pinouty/laskakit-espink-pinout/)

## Displej, grafika a baterie

- **GDEM075F52** má 7,5″, rozlišení **800 × 480 px**, řadič **JD79665AA** a čtyři barvy. Dokumentace LaskaKit pro tento panel uvádí DIP **OFF/OFF**. Typická obnova trvá asi 22 sekund při pokojové teplotě. [Dokumentace panelu](https://www.laskakit.cz/user/related_files/gdem075f52.pdf) · [Tabulka DIP přepínačů](https://github.com/LaskaKit/ESPink#dip-switch-positions)
- [Lokální ovladač GDEM075F52](lib/laskakit_epaper/src/laskakit_GDEM075F52.hpp) používá framebuffer o velikosti **96 000 bajtů**, dva bity na pixel. Aplikační barvy jsou v pořadí černá, bílá, červená, žlutá. Kódy ve framebufferu jsou odpovídajícím způsobem `00`, `01`, `11`, `10`. Veškerá grafika se kreslí na ESPinku přes Adafruit GFX a adaptér `DisplayGraphics`. Českou diakritiku řeší `printCzech()`. [Hlavní kód](src/main.cpp)
- Používá se **úplná obnova displeje**. Částečná obnova se zkoušela na zařízení, při ní se zabarvovaly i okolní plochy a záhlaví bylo hůř čitelné. S omezením blikání pomáhá prodloužení intervalu celé obnovy. Ovladač po dokončení vypíná panel a zavádí jej do jeho vlastního spánku. Čekání na BUSY obvykle využívá lehký spánek ESP32. Při zobrazení portálu se lehký spánek během obnovy vypne kvůli Wi‑Fi. [Ovladač panelu](lib/laskakit_epaper/src/laskakit_GDEM075F52.hpp) · [Čekání na BUSY](lib/laskakit_epaper/src/epdbus.hpp)
- Záhlaví je vysoké **54 px** a má červenou linku. Vlevo je název vybraného sídla, vpravo ikona baterie a procenta. Dva grafy jsou vlevo, třídenní předpověď je v pravé čtvrtině a zprávy nebo informace k Wi‑Fi jsou ve spodním pásu. Graf teploty je červený. Graf vlhkosti má černou křivku a žlutý akcent. [Vykreslení obrazovky](src/main.cpp)
- Baterie se měří při vykreslování. `analogReadMilliVolts()` se vzorkuje osmkrát na GPIO 9. Napětí na článku vychází z poměru děliče **1,769**. Procenta jsou odhad z napěťové křivky pro 1S LiPo, přibližně 0 % při 3,30 V a 100 % při 4,20 V. Chybné nebo neplatné měření zobrazuje `-- %`. Odhad ovlivňuje zatížení a nabíjení. Výdrž baterie a přesnost ukazatele na tomto kusu nejsou změřené. [Výpočet v hlavním kódu](src/main.cpp) · [Měření napětí na ESPinku](https://github.com/LaskaKit/ESPink)

## Podporovaná čidla

Firmware vyhledává známé adresy na I²C při měření. Jeden typ čidla má při skenování jeden záznam, tak se použije první detekovaná adresa daného typu. Tabulka uvádí podporu ve firmwaru. [Detekce a ovladače čidel](include/sensor.hpp)

| Čidlo | Adresy I²C | Data a způsob čtení |
| --- | --- | --- |
| Sensirion SHT4x | `0x44`, `0x45`, `0x46` | Teplota a relativní vlhkost, měření `measureLowestPrecision()`, hodnoty pouze v grafech, pokud je zvoleným zdrojem |
| Bosch BME280 | `0x76`, `0x77` | Teplota, relativní vlhkost a tlak v hPa |
| Sensirion SCD4x, v rozhraní SCD41 | `0x62` | Teplota, relativní vlhkost a CO₂ v ppm, jednorázové měření |
| Sensirion STCC4 | `0x64`, `0x65` | Teplota, relativní vlhkost a CO₂ v ppm, přibližně 30 s zahřívání |
| Sensirion SGP41 | `0x59` | Surové signály VOC a NOx, přibližně 10 s kondicionování |

Grafy společně používají první čidlo s platnými údaji v pořadí **BME280 → SHT4x → SCD4x → STCC4**. Při změně zdroje začne nová historie. Chybějící vzorek může vytvořit mezeru. Firmware drží poslední výsledky pro obnovy displeje mezi dvěma měřeními. Pro plánování spotřeby zohledni zahřívání čidel. SCD4x nyní čeká v cyklu na dostupné měření, což při ladění závady může vysvětlit delší dobu vzhůru. [Záznam historie](src/main.cpp) · [Časování čidel](include/sensor.hpp)

## Wi‑Fi, poloha a online zdroje

- Po každém zapnutí nebo resetu se otevře místní AP `ESPink-XXXXXX`, kde přípona vychází z MAC adresy. Výchozí heslo AP je `epaper-setup`, adresa `http://192.168.4.1`. Název sítě, heslo a QR kód se zobrazují dole. Server portálu běží přímo v zařízení přes **WiFiManager**. [Parametry portálu](include/wifi_setup.hpp) · [Implementace portálu](src/wifi_setup.cpp)
- Portál se zavře **po 2 minutách bez asociace**. První asociace klienta s AP spustí **10minutovou lhůtu od připojení**. Další klient ji neposouvá. Uložení může portál ukončit dřív. Po ukončení se ESPink připojí k uložené síti, pokud je dostupná, a po síťových úlohách Wi‑Fi vypne. Za běžného probouzení z hlubokého spánku se portál automaticky neotevírá při každém měření. Po výpadku může firmware nabídnout portál a síť zkouší znovu zhruba po 10 minutách. [Časování portálu](src/wifi_setup.cpp) · [Plánování sítě](src/main.cpp)
- V **Configure WiFi** se nastavují síť, město, časové intervaly a maximální rozsah grafů. Pokud měníš pouze ostatní nastavení, pole Wi‑Fi nech prázdná. ESPink dává přednost poslední uložené síti a uchovává až pět profilů. `Preferences` používá jmenný prostor `weather-wifi` a klíče `profiles` a `station-config`. Načítání zachovává kompatibilitu se staršími formáty nastavení polohy. [Uložení a migrace nastavení](src/wifi_setup.cpp)
- Polohu lze zvolit v seznamu nebo klepnutím na offline mapu, která vybere nejbližší sídlo z katalogu. Základní český seznam doplňuje **2 904 sídel do 60 km od Pardubic**. Souřadnice se ukládají v měřítku `100000`. Data mapy se obsluhují z flash přes `/pardubicko.js`. [Výběr polohy](src/location_picker.cpp) · [Katalog měst](include/city_catalog.hpp) · [Regionální katalog](include/pardubice_places.inc) · [GeoNames](https://www.geonames.org/export/) · [Natural Earth](https://www.naturalearthdata.com/downloads/10m-cultural-vectors/10m-admin-0-countries/)
- **Předpověď** se načítá přímo z Open‑Meteo přes HTTPS podle souřadnic vybraného sídla. Zobrazuje další tři dny, minimum a maximum teploty, kód počasí a pravděpodobnost srážek. Cache může při výpadku zůstat zobrazena až 24 hodin. Hodiny pro ověření HTTPS se synchronizují přes NTP. [Načítání předpovědi](src/forecast.cpp) · [Open‑Meteo Forecast API](https://open-meteo.com/en/docs)
- **Zprávy** jsou poslední dva titulky a data z městského XML exportu Pardubic. Firmware čte pouze začátek exportu a udržuje výsledek v RTC. Při zjištěném výpadku internetu se ve spodním pásu místo zpráv zobrazí postup nastavení Wi‑Fi. [Načítání zpráv](src/local_news.cpp) · [Otevřená data Pardubic](https://pardubice.eu/open-data)

## Plánování úloh a paměť

| Nastavení portálu | Výchozí hodnota | Povolený rozsah |
| --- | ---: | ---: |
| Obnova displeje | 10 min | 1–1 440 min |
| Měření čidel | 2 min | 2–1 440 min |
| Stažení předpovědi | 180 min | 10–1 440 min |
| Maximální délka historie grafů | 24 h | 1–24 h |

Úlohy mají samostatné termíny. `setup()` vykoná ty, které jsou na řadě, stáhne online data podle potřeby a před hlubokým spánkem vypne větev periferií přes GPIO 47. ESP32 nastaví časovač na nejbližší další termín. Hlavní smyčka `loop()` je prázdná. Panel si drží poslední obraz bez napájení. [Hlavní kód](src/main.cpp) · [Meze intervalů](include/station_timing.hpp)

Historie je kruhový buffer pro **721 vzorků**, při dvouminutovém měření pokrývá 24 hodin včetně krajního vzorku. Jeden vzorek zabírá 8 bajtů a nese relativní čas a hodnoty v desetinách °C a procentního bodu. Historie, poslední výsledky, časovače a cache dat jsou v RTC paměti přes hluboký spánek. Po resetu či odpojení napájení se historie začíná plnit znovu. Volba v portálu určuje horní mez grafů. Osa začíná na 1 hodině a postupně se rozšiřuje podle stáří nejstaršího vzorku. Při zvětšování bufferů zkontroluj zvlášť údaj `RTC SLOW` ve výpisu sestavení. [Definice historie](include/weather_history.hpp)

## Rozsah ověření a orientace v kódu

- Pro `espink-v3` prošlo sestavení firmwaru se současným rozložením a portálem. Dříve se zkoušel skutečný XML export města a v simulaci rozložení obrazovky i časové limity portálu. Fyzicky je doloženo zabarvování panelu při pokusu o částečnou obnovu. Nové časování portálu, přesnost procent baterie a výdrž nejsou ověřené na konkrétním zařízení.
- Rozložení, jasně čitelné české popisky a plánování úloh jsou v [src/main.cpp](src/main.cpp). Portál a nastavení jsou v [src/wifi_setup.cpp](src/wifi_setup.cpp). Nastavení desky je v [include/boards.hpp](include/boards.hpp), ovladač displeje je v [lib/laskakit_epaper](lib/laskakit_epaper) a generátor QR kódu v [lib/QRCode](lib/QRCode).
- Uživatelský návod a původ převzatého kódu jsou v [README.md](README.md).
