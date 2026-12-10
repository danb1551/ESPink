# Lokální meteostanice

Firmware je určený pro ESPink v3 s displejem GDEM075F52 (800 × 480 px). ESP32 čte čidla, uchovává historii a vytváří celý obraz přímo na desce. Pro předpověď na další tři dny si stáhne data z veřejného API Open‑Meteo.

Firmware automaticky vyhledává čidla na I²C. Připojení na ESPink v3 používá SDA na GPIO 42 a SCL na GPIO 2. Displej komunikuje po SPI.

| Čidlo | Zobrazované hodnoty |
| --- | --- |
| SHT4x | Teplota a relativní vlhkost v grafech |
| BME280 | Teplota, relativní vlhkost a tlak |
| SCD41, STCC4 | Teplota, relativní vlhkost a CO₂ |
| SGP41 | Surové signály VOC a NOx |

## Grafy a interval měření

V záhlaví je název vybraného města a stav baterie. Procenta jsou orientační odhad z napětí jednočlánkové LiPo baterie naměřeného při obnově displeje.

Displej ukazuje graf teploty, graf vlhkosti a samostatné hodnoty z čidel BME280, SCD41, STCC4 a SGP41. Pro oba grafy firmware používá první čidlo s platnými údaji v pořadí BME280, SHT4x, SCD41, STCC4. Při změně zdroje začne novou historii. Bez platného měření graf zobrazí čekání nebo mezeru v historii.

ESP32 ve výchozím nastavení měří každé dvě minuty, obnovuje celý displej každých deset minut a stahuje předpověď každé tři hodiny. Každá z těchto činností má vlastní interval. Když je displej na řadě dřív než čidla, zobrazí poslední měření. Novou předpověď a změnu polohy zobrazí hned. Firmware uchovává nejvýše 24 hodin měření v RTC paměti přes hluboký spánek. Oba grafy začínají rozsahem jedné hodiny a automaticky ho prodlužují po celých hodinách podle stáří nejstaršího vzorku, nejvýš do nastaveného limitu. Snížení limitu uložená měření nemaže. Po resetu nebo odpojení napájení se historie začíná plnit znovu.

## Předpověď, místní zprávy a Wi‑Fi

Třídenní předpověď je v pravém sloupci. Ve spodním pásu jsou nejnovější dva titulky a data z [otevřených dat města Pardubic](https://pardubice.eu/open-data). Titulky se stahují při stejném připojení jako předpověď a zobrazí se při obnově displeje.

Po každém zapnutí vytvoří ESPink nastavovací síť `ESPink-XXXXXX`. Ve spodním pásu se ukáže její název, heslo a QR kód. Připoj telefon a v portálu vyber síť a zadej její heslo. Pokud se portál sám neotevře, zadej `http://192.168.4.1`. Když se nikdo nepřipojí, portál se po dvou minutách zavře. Od prvního připojení k nastavovací síti běží deset minut. Po uložení sítě nebo nastavení může portál skončit dřív. Po zavření se ESPink zkusí vrátit na uloženou síť, stáhne dostupná data, vypne Wi-Fi a přejde do běžného režimu spánku. Portál znovu otevřeš vypnutím a zapnutím stanice.

V portálu otevři **Configure WiFi**. V sekci **Intervaly v minutách** nastav obnovu displeje (1–1 440), měření čidel (2–1 440) a stažení předpovědi (10–1 440). V poli **Maximální délka historie grafů (hodiny)** vyber 1 až 24 hodin. Výchozí hodnota je 24 hodin. Pokud měníš jen intervaly, historii nebo polohu, nech název a heslo Wi‑Fi prázdné a stiskni **Save**. Portál uloží nastavení do paměti, takže přetrvá vypnutí, a ESPink se pokusí vrátit na uloženou síť.

Město vyber ze seznamu nebo klepni na mapu. Klepnutím se vybere nejbližší město nebo obec z mapy a portál zobrazí její název. Offline mapa začíná u Pardubic a zobrazuje **2 904 sídel do 60 km od města**. Menší sídla dostávají popisky při přiblížení. Tlačítkem **Celé Česko** se vrátíš k přehledu republiky. Uložený název se zobrazí na displeji i v potvrzení portálu.

Každé sídlo má pevné souřadnice a jedinečné ID. Souřadnice celostátního katalogu pocházejí z [GeoNames](https://www.geonames.org/) přes [Open‑Meteo Geocoding](https://open-meteo.com/en/docs/geocoding-api). Regionální vrstva je výběr obydlených sídel z [dat GeoNames pod licencí CC BY 4.0](https://www.geonames.org/export/), filtrovaný podle vzdálenosti od středu Pardubic (50,04075° N, 15,77659° E). Obrys země pochází z [Natural Earth](https://www.naturalearthdata.com/downloads/10m-cultural-vectors/10m-admin-0-countries/). Firmware předává souřadnice vybraného sídla přímo [API předpovědi Open‑Meteo](https://open-meteo.com/en/docs). Před výběrem polohy zobrazuje místní měření a výzvu k nastavení předpovědi.

ESPink zapíná Wi-Fi po startu, při ručním vyvolání nastavení a při stahování předpovědi podle zvoleného intervalu. Pokud se připojení nebo stažení nezdaří, pokus zopakuje zhruba po deseti minutách. Když se nepřipojí ke známé síti, nabídne portál a při dalších pokusech zkouší uložené sítě. Po ukončení síťových operací Wi-Fi vypne.

Při výpadku internetu dál běží místní měření. ESPink může zobrazit poslední staženou předpověď až 24 hodin.

## Sestavení a nahrání

Ovladač displeje je v `lib/laskakit_epaper`, konfigurace desky a čtení čidel v `include`. Celou složku můžeš použít jako kořen samostatného repozitáře. PlatformIO při prvním sestavení stáhne platformu a knihovny z `platformio.ini`. Příkazy spusť ve složce s tímto README.

```sh
pio run
pio run -t upload
```

## Původ kódu

Firmware vychází z projektu LaskaKit Živý obraz. Soubor `LICENSE` je převzatý z původního projektu. Ovladač GDEM075F52 pochází z [knihovny LaskaKit Epaper](https://github.com/LaskaKit/laskakit_epaper/tree/ef35fc9b33ba41845a8605dc066141833e7bd3d3), jejíž převzatá revize neobsahuje samostatný licenční soubor.
