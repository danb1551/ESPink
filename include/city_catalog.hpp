#pragma once

#include <cstdint>

namespace CityCatalog {

struct City {
    uint32_t id;
    const char* name;
    const char* region;
    float latitude;
    float longitude;
};

// GeoNames locations verified with the Open-Meteo Geocoding API.
inline constexpr City cities[] = {
    {3067696, "Praha", "Praha", 50.08804f, 14.42076f},
    {3073699, "Kladno", "Středočeský kraj", 50.14734f, 14.10285f},
    {3073371, "Kolín", "Středočeský kraj", 50.02806f, 15.19980f},
    {3072463, "Kutná Hora", "Středočeský kraj", 49.94839f, 15.26816f},
    {3070544, "Mladá Boleslav", "Středočeský kraj", 50.41135f, 14.90318f},
    {3067542, "Příbram", "Středočeský kraj", 49.68988f, 14.01043f},
    {3077916, "České Budějovice", "Jihočeský kraj", 48.97447f, 14.47434f},
    {3077889, "Český Krumlov", "Jihočeský kraj", 48.81091f, 14.31521f},
    {3074149, "Jindřichův Hradec", "Jihočeský kraj", 49.14404f, 15.00301f},
    {3068293, "Písek", "Jihočeský kraj", 49.30880f, 14.14750f},
    {3064379, "Tábor", "Jihočeský kraj", 49.41441f, 14.65780f},
    {3076587, "Domažlice", "Plzeňský kraj", 49.44049f, 12.92976f},
    {3073660, "Klatovy", "Plzeňský kraj", 49.39552f, 13.29505f},
    {3068160, "Plzeň", "Plzeňský kraj", 49.74747f, 13.37759f},
    {3077835, "Cheb", "Karlovarský kraj", 50.07963f, 12.37392f},
    {3073803, "Karlovy Vary", "Karlovarský kraj", 50.23271f, 12.87117f},
    {3065617, "Sokolov", "Karlovarský kraj", 50.18130f, 12.64010f},
    {3077244, "Děčín", "Ústecký kraj", 50.78215f, 14.21478f},
    {3077685, "Chomutov", "Ústecký kraj", 50.46048f, 13.41779f},
    {3070291, "Most", "Ústecký kraj", 50.50301f, 13.63617f},
    {3064288, "Teplice", "Ústecký kraj", 50.64040f, 13.82451f},
    {3063548, "Ústí nad Labem", "Ústecký kraj", 50.66070f, 14.03227f},
    {3077929, "Česká Lípa", "Liberecký kraj", 50.68551f, 14.53764f},
    {3074603, "Jablonec nad Nisou", "Liberecký kraj", 50.72431f, 15.17108f},
    {3071961, "Liberec", "Liberecký kraj", 50.76711f, 15.05619f},
    {3063853, "Turnov", "Liberecký kraj", 50.58356f, 15.15186f},
    {3074967, "Hradec Králové", "Královéhradecký kraj", 50.20923f, 15.83277f},
    {3074204, "Jičín", "Královéhradecký kraj", 50.43723f, 15.35162f},
    {3070122, "Náchod", "Královéhradecký kraj", 50.41670f, 16.16289f},
    {3063907, "Trutnov", "Královéhradecký kraj", 50.56101f, 15.91270f},
    {3077539, "Chrudim", "Pardubický kraj", 49.95109f, 15.79558f},
    {3068582, "Pardubice", "Pardubický kraj", 50.04075f, 15.77659f},
    {3064454, "Svitavy", "Pardubický kraj", 49.75594f, 16.46829f},
    {3063546, "Ústí nad Orlicí", "Pardubický kraj", 49.97387f, 16.39361f},
    {3075919, "Havlíčkův Brod", "Kraj Vysočina", 49.60690f, 15.57937f},
    {3074199, "Jihlava", "Kraj Vysočina", 49.39610f, 15.59124f},
    {3064104, "Třebíč", "Kraj Vysočina", 49.21492f, 15.88166f},
    {3061695, "Žďár nad Sázavou", "Kraj Vysočina", 49.56263f, 15.93924f},
    {3079273, "Blansko", "Jihomoravský kraj", 49.36304f, 16.64446f},
    {3078610, "Brno", "Jihomoravský kraj", 49.19522f, 16.60796f},
    {3078773, "Břeclav", "Jihomoravský kraj", 48.75897f, 16.88203f},
    {3075654, "Hodonín", "Jihomoravský kraj", 48.84893f, 17.13244f},
    {3061344, "Znojmo", "Jihomoravský kraj", 48.85550f, 16.04880f},
    {3074281, "Jeseník", "Olomoucký kraj", 50.22937f, 17.20464f},
    {3069011, "Olomouc", "Olomoucký kraj", 49.59552f, 17.25175f},
    {3067421, "Prostějov", "Olomoucký kraj", 49.47188f, 17.11184f},
    {3067580, "Přerov", "Olomoucký kraj", 49.45511f, 17.45090f},
    {3064673, "Šumperk", "Olomoucký kraj", 49.96528f, 16.97061f},
    {3072649, "Kroměříž", "Zlínský kraj", 49.29785f, 17.39312f},
    {3063739, "Uherské Hradiště", "Zlínský kraj", 49.06975f, 17.45969f},
    {3062339, "Vsetín", "Zlínský kraj", 49.33871f, 17.99619f},
    {3061370, "Zlín", "Zlínský kraj", 49.22645f, 17.67065f},
    {3076127, "Frýdek-Místek", "Moravskoslezský kraj", 49.68333f, 18.35000f},
    {3073788, "Karviná", "Moravskoslezský kraj", 49.84452f, 18.49166f},
    {3069305, "Nový Jičín", "Moravskoslezský kraj", 49.59438f, 18.01028f},
    {3068927, "Opava", "Moravskoslezský kraj", 49.93866f, 17.90257f},
    {3068799, "Ostrava", "Moravskoslezský kraj", 49.83465f, 18.28204f},
};

inline const City* find(uint32_t id)
{
    for (const auto& city : cities) {
        if (city.id == id) {
            return &city;
        }
    }
    return nullptr;
}

} // namespace CityCatalog
