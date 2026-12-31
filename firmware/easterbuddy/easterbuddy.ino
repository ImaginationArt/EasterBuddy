// ===================================================================
//  EasterBuddy - Oster-Kueken Edition (Firmware 1.0, DE / EN)
//  Board: Waveshare ESP32-S3-Touch-AMOLED-1.75 (CO5300, 466x466, QSPI)
//  Kompakt & offline - OHNE Bluetooth, OHNE WLAN.
//
//  Bedienung am EasterBuddy
//   Kurzes Antippen (Gesicht)           = Piep! / suesse Reaktion
//   Streicheln (Halten auf Gesicht)     = Foto-Look (Pastell-Boegen + Schnabel)
//   Schuetteln (QMI8658 IMU)            = Kringel-Augen (Schwindel-Effekt)
//   Wischen links / rechts              = Gesicht <-> Tag (3) <-> Woche <-> Monat <-> Erfolge
//   Hoch- / Runter-Wischen              = Einstellungen (1/2 <-> 2/2, nochmal = Zurueck)
//   Doppeltippen (Gesicht/Erfolge/Menue)= Tages-/Statistik-Overlay
//   BOOT-Taste kurz / mittel / lang     = Augenform / Farbe / Drehung (90 Grad)
// ===================================================================
#include <Arduino_GFX_Library.h>
#include <Preferences.h>
#include <Wire.h>
#include <time.h>
#include <sys/time.h>
#include "TouchDrv.hpp"  // SensorLib: CST92xx Touch-Treiber
#ifndef CST92XX_SLAVE_ADDRESS
#define CST92XX_SLAVE_ADDRESS 0x5A
#endif
#define RTC_ADDR     0x51  // PCF85063 RTC auf dem gemeinsamen I2C-Bus
#define AXP2101_ADDR 0x34  // X-Powers AXP2101 PMIC auf dem gemeinsamen I2C-Bus

// ---------------------------------------------------- Hardware
#define LCD_CS    12
#define LCD_SCLK  38
#define LCD_SDIO0 4
#define LCD_SDIO1 5
#define LCD_SDIO2 6
#define LCD_SDIO3 7
#define LCD_RST   39
#define LCD_TE    13
#define TP_INT    11
#define TP_RST    40
#define I2C_SDA   15
#define I2C_SCL   14
static const int16_t W = 466, H = 466;
// Falls das Bild leicht verschoben wirkt: hier 0 oder 6 probieren
#define COL_OFFSET 6
#define BOOT_PIN 0

Arduino_DataBus *bus = new Arduino_ESP32QSPI(LCD_CS, LCD_SCLK, LCD_SDIO0, LCD_SDIO1, LCD_SDIO2, LCD_SDIO3);
Arduino_CO5300 *panel = new Arduino_CO5300(bus, LCD_RST, 0, W, H, COL_OFFSET, 0, 0, 0);
Arduino_Canvas *gfx = nullptr;
TouchDrvCST92xx touch;

// ---------------------------------------------------- Display- & Kueken-Konstanten
#define COL_BLACK 0x0000
#define COL_WHITE 0xFFFF
#define COL_GREY  0x7BEF
#define CX 233
#define CY 233
#define EYES_Y  (CY - 34)
#define BEAK_Y  (CY + 24)
#define EYE_DIST 98
#define EYE_RX   42
#define EYE_RY   52
#define BLINK_CLOSE 90
#define BLINK_HOLD  45
#define BLINK_OPEN  150

struct Rgb { uint8_t r, g, b; };
static const Rgb PALETTE[] = {
  {112, 232, 240},  // 0: Pastell-Mix (Foto-Verlauf Cyan -> Creme-Gelb!)
  {82, 212, 255},   // 1: Himmelblau
  {255, 224, 92},   // 2: Sonnengelb
  {118, 242, 165},  // 3: Fruehlingsgruen
  {255, 178, 128},  // 4: Pfirsich
  {198, 148, 255},  // 5: Flieder
  {255, 128, 146},  // 6: Koralle
  {255, 255, 255},  // 7: Weiss
};
static const int PAL_N = sizeof(PALETTE) / sizeof(PALETTE[0]);
static const char *PAL_NAMES_DE[8] = {"Pastell-Mix", "Himmel", "Sonne", "Fr\303\274hling", "Pfirsich", "Flieder", "Koralle", "Wei\303\237"};
static const char *PAL_NAMES_EN[8] = {"Pastel Mix", "Sky Blue", "Sunny", "Spring", "Peach", "Lilac", "Coral", "White"};

static const int SPEC_COL_BASE = PAL_N;  // 8=Oster-Pastell, 9=Fruehlingswiese, 10=Regenbogen
static const int SPEC_COL_N = 3;
static const char *SPEC_COL_NAMES_DE[3] = {"Oster-Mix", "Wiese", "Regenbogen"};
static const char *SPEC_COL_NAMES_EN[3] = {"Easter Mix", "Meadow", "Rainbow"};
static const uint8_t SPEC_COL_REQ[3] = {2, 4, 6};

static const int ACC_N = 6;  // 0=Keins, 1=Eierschale, 2=Hasenohren, 3=Blumenkranz, 4=Schmetterling, 5=Krone
static const char *ACC_NAMES_DE[6] = {"Keins", "Eierschale", "Hasenohren", "Blumen", "Falter", "Krone"};
static const char *ACC_NAMES_EN[6] = {"None", "Eggshell", "Bunny Ears", "Flowers", "Butterfly", "Crown"};
static const uint8_t ACC_REQ_LVL[6] = {1, 2, 3, 4, 5, 7};

static const int SHAPE_N = 4;
static const char *SHAPE_NAMES_DE[4] = {"Oval", "Kreis", "Kapsel", "Kuller"};
static const char *SHAPE_NAMES_EN[4] = {"Oval", "Circle", "Capsule", "Round"};

static const uint8_t BRI_VALS[3] = {90, 165, 255};
static const char *BRI_LABELS_DE[3] = {"Eco", "Mittel", "Hell"};
static const char *BRI_LABELS_EN[3] = {"Eco", "Medium", "Bright"};

static const char *MON_FULL_DE[12] = {"JANUAR", "FEBRUAR", "M\303\204RZ", "APRIL", "MAI", "JUNI", "JULI", "AUGUST", "SEPTEMBER", "OKTOBER", "NOVEMBER", "DEZEMBER"};
static const char *MON_FULL_EN[12] = {"JANUARY", "FEBRUARY", "MARCH", "APRIL", "MAY", "JUNE", "JULY", "AUGUST", "SEPTEMBER", "OCTOBER", "NOVEMBER", "DECEMBER"};
static const char *WD_FULL_DE[7] = {"SONNTAG", "MONTAG", "DIENSTAG", "MITTWOCH", "DONNERSTAG", "FREITAG", "SAMSTAG"};
static const char *WD_FULL_EN[7] = {"SUNDAY", "MONDAY", "TUESDAY", "WEDNESDAY", "THURSDAY", "FRIDAY", "SATURDAY"};

enum Expr {
  E_NEUTRAL, E_HAPPY, E_CHIRP, E_SQUINT, E_STAR, E_SPIRAL,
  E_SURPRISED, E_SKEPTIC, E_SLEEPY, E_LOVE, E_WINK,
  E_BLUSH, E_CURIOUS, E_LAUGH, E_SPARKLE, E_EXHAUSTED, E_COUNT
};
enum Page { P_EYES, P_DAILY, P_WEEKLY, P_MONTHLY, P_ACHIEV, P_SETTINGS, P_COUNT };
static const int MAIN_PAGE_N = 5;  // Gesicht, Tag (3), Woche, Monat, Erfolge

// ---------------------------------------------------- 10 Oster-Level & 12 Erfolge
static const int LVL_N = 10;
static const int ACH_N = 12;
static const uint32_t LVL_XP[10] = {0, 80, 220, 420, 680, 1000, 1400, 1850, 2400, 3000};
static const char *LVL_TITLES_DE[10] = {
  "K\303\274ken-Ei", "Piep-Start", "Sonnenschein", "Bl\303\274ten-Kind", "Nest-Freund",
  "Fr\303\274hlings-Star", "Pastell-Held", "Wiesen-Gl\303\274ck", "Gold-K\303\274ken", "Oster-Legende"
};
static const char *LVL_TITLES_EN[10] = {
  "Little Egg", "First Cheep", "Sunshine", "Blossom Pal", "Nest Friend",
  "Spring Star", "Pastel Hero", "Meadow Joy", "Golden Chick", "Easter Legend"
};

struct AchDef {
  const char *title;
  const char *desc;
};
static const AchDef ACH_DEFS_DE[12] = {
  {"Erstes Piep", "1. Quest erledigt"},
  {"Piep-Konzert", "10x gepiept"},
  {"Tages-Trio", "3 Tages-Quests an 1 Tag"},
  {"Wochen-Star", "1. Wochen-Quest erledigt"},
  {"Monats-Gl\303\274ck", "1. Monats-Quest erledigt"},
  {"Fr\303\274hlings-Mut", "5 Quests erledigt"},
  {"Bl\303\274ten-Sammler", "15 Quests erledigt"},
  {"Osternest-Profi", "30 Quests erledigt"},
  {"3 aktive Tage", "An 3 Tagen gequestet"},
  {"7 aktive Tage", "An 7 Tagen gequestet"},
  {"K\303\274ken-Freund", "Level 5 erreicht"},
  {"Oster-Legende", "Level 10 oder 50 Quests"},
};
static const AchDef ACH_DEFS_EN[12] = {
  {"First Cheep", "1st quest completed"},
  {"Chirp Choir", "Chirped 10 times"},
  {"Daily Trio", "3 daily quests in 1 day"},
  {"Weekly Star", "1st weekly quest done"},
  {"Monthly Joy", "1st monthly quest done"},
  {"Spring Spark", "5 quests completed"},
  {"Bloom Keeper", "15 quests completed"},
  {"Nest Master", "30 quests completed"},
  {"3 Active Days", "Quested on 3 days"},
  {"7 Active Days", "Quested on 7 days"},
  {"Chick Friend", "Reached level 5"},
  {"Easter Legend", "Lvl 10 or 50 quests"},
};

// ---------------------------------------------------- Globaler Zustand
Preferences prefs;
static uint8_t lang = 0;
static bool langSetupActive = false;
static uint8_t rotK = 1;
static uint8_t colIdx = 0, eyeShape = 0, accIdx = 0;
static uint8_t briLevel = 2;
static uint8_t page = P_EYES, setPage = 0, prevMainPage = P_EYES;
static Expr cur = E_NEUTRAL, nxt = E_NEUTRAL;
static bool blinking = false, swapPending = false, keepSide = false, touchOk = false, touching = false;
static bool rtcOk = false;
static bool pmuOk = false, battPresent = false, battCharging = false, lowBattMode = false;
static uint8_t battPct = 100, lowBattHits = 0;
static bool imuOk = false;
static uint8_t imuAddr = 0x6B;
static bool emotionsOn = true, chirpTextOn = true, fotoDefault = false;
static float lid = 1.0f;
static int skepSide = 1;
static uint32_t blinkT0 = 0, nextBlink = 2600, exprUntil = 3200, nextGaze = 1200, lastFrame = 0, joyUntil = 0;
static float gx = 0, gy = 0, tx = 0, ty = 0;
static int lxLog = CX, lyLog = CY;
static bool dayOverlayActive = false;
static uint32_t dayOverlayAt = 0, lastGlobalTap = 0;
static uint8_t lastTapPage = P_EYES;

// Quests & Erfolge
static bool questConfirmActive = false;
static uint8_t confirmKind = 0, confirmSlot = 0;
static uint32_t questCelebUntil = 0;
static uint16_t questCelebXp = 0;
static uint8_t questCelebOldLvl = 1, questCelebNewLvl = 1;
static char questCelebNote[48] = {0};
static char questCelebAch[48] = {0};
static uint32_t qXp = 0;
static uint16_t qDoneD = 0, qDoneW = 0, qDoneM = 0, qChirps = 0;
static uint16_t qStreak = 0, qAchBits = 0;
static uint8_t qDailyDoneMask = 0, qWeeklyDone = 0, qMonthlyDone = 0;
static int32_t qLastD = 0, qLastW = 0, qLastM = 0, qLastActiveDay = 0;
static uint16_t qOffD = 0, qOffW = 0, qOffM = 0;
static uint8_t qSkipD[3] = {0, 0, 0};
static uint8_t qSkipW = 0, qSkipM = 0;
static uint8_t achPage = 0;

// ---------------------------------------------------- Zweisprachige Oster-/Fruehlings-Quests (PROGMEM)
static const char * const Q_DAILY_DE[] PROGMEM = {
  "\303\226ffne morgens das Fenster und atme 5-mal frische Luft ein.",
  "Finde heute drau\303\237en eine bl\303\274hende Blume oder bunte Knospe.",
  "Geh 15 Minuten spazieren und lausche bewusst dem Vogelgezwitscher.",
  "Such dir einen sonnigen Platz und genie\303\237e 5 Minuten warmes Licht.",
  "Mach ein Foto von einem sch\303\266nen gr\303\274nen Blatt oder Zweig.",
  "Z\303\244hle auf deinem Weg heute 3 verschiedene Fr\303\274hlingsfarben.",
  "Gie\303\237e eine Pflanze oder bespr\303\274he ihre Bl\303\244tter mit frischem Wasser.",
  "Setz dich kurz auf eine Bank drau\303\237en, ganz ohne Handy.",
  "Schau heute einmal bewusst nach oben in die Wolken.",
  "Finde einen kleinen Stein, ein Blatt oder eine Feder als Andenken.",
  "Dreh nach dem Essen eine entspannte Runde um den Block.",
  "Riech bewusst an einer Blume, frischem Gras oder Regenluft.",
  "Beobachte 2 Minuten lang einen Vogel, eine Biene oder Wolken.",
  "Sammle eine kleine Handvoll frische Luft auf dem Balkon.",
  "Geh heute eine kleine Abk\303\274rzung durch einen Park oder Gr\303\274nstreifen.",
  "Stell einen kleinen frischen Zweig oder eine Blume ins Glas.",
  "Achte heute drau\303\237en auf einen Schmetterling oder Marienk\303\244fer.",
  "Nimm dir 10 Minuten Zeit f\303\274r einen kleinen Licht-Spaziergang.",
  "Schau dir heute den Sonnenuntergang oder die Abendd\303\244mmerung an.",
  "Lass dir den Wind kurz ins Gesicht wehen und l\303\244chle dabei.",
  "Mach ein Foto vom Himmel in deiner liebsten Farbe heute.",
  "Such drau\303\237en eine Spur vom nahenden Fr\303\274hling und freu dich kurz.",
  "Streck die Arme hoch zum Himmel und r\303\244kle dich richtig ausgiebig.",
  "Finde eine h\303\274bsche Wiese oder Ecke, die Ruhe ausstrahlt.",
  "H\303\266r 3 Minuten lang nur auf Naturger\303\244usche statt Musik.",
  "Geh heute 500 Schritte mehr als gestern, ganz entspannt.",
  "Entdecke heute auf deinem Weg einen Baum, der dir gef\303\244llt.",
  "Nimm dir kurz Zeit, eine kleine Pflanze genau anzuschauen.",
  "Schau dir abends kurz den Mond oder die ersten Sterne an.",
  "L\303\274fte heute abend dein Zimmer f\303\274r 10 Minuten richtig frisch durch.",
  "L\303\244chle heute der ersten Person entgegen, die du triffst.",
  "G\303\266nn dir ein gro\303\237es Glas frisches Wasser mit Zitrone.",
  "Summ oder pfeif heute ein fr\303\266hliches Lied vor dich hin.",
  "Schenk jemandem heute ein ehrliches, kleines Kompliment.",
  "Mach eine 5-Minuten-Tanzpause zu deinem liebsten Gute-Laune-Song.",
  "Trink deinen Kaffee oder Tee heute einmal ganz in Ruhe.",
  "Schick einem lieben Menschen eine kurze Hallo-Nachricht.",
  "Schreib eine Sache auf, die dich heute zum Schmunzeln brachte.",
  "Lach heute einmal ganz bewusst \303\274ber eine Kleinigkeit.",
  "Stell dir eine bunte Sch\303\274ssel Obst oder einen leckeren Snack hin.",
  "Mach heute ein lustiges Selfie oder ein h\303\274bsches Tierfoto.",
  "Leg ein Lieblingstier- oder K\303\274ken-Video ein f\303\274r 2 Minuten Grinsen.",
  "Bedank dich heute einmal extra freundlich bei jemandem.",
  "Mach dir deinen Arbeits- oder Wohnplatz 3 Minuten h\303\274bscher.",
  "H\303\266r heute ein Lied, das dich sofort an Sonne erinnert.",
  "G\303\266nn dir heute 10 Minuten nur f\303\274r dein Lieblingshobby.",
  "Nimm dir heute bewusst eine kurze Bildschirm-Pause.",
  "Probier eine neue Tee-Sorte, Saft-Schorle oder Obst-Mischung.",
  "Sag dir heute selbst einmal leise: Das mache ich richtig gut.",
  "Zieh heute ein Kleidungsst\303\274ck in einer freundlichen Farbe an.",
  "Verschicke heute ein s\303\274\303\237es Fr\303\274hlings-Foto an einen Freund.",
  "Such dir ein sch\303\266nes Zitat oder einen guten Gedanken f\303\274r heute.",
  "Mach 10 lockere Hampelm\303\244nner oder eine schnelle Streckrunde.",
  "Erinnere dich an einen lustigen Moment aus dem letzten Jahr.",
  "Lass dir heute beim Gehen bewusst etwas mehr Zeit.",
  "Streichele ein Haustier oder eine weiche Decke zum Entspannen.",
  "Schau ein kurzes Video, das dir sofort gute Laune macht.",
  "Decke deinen Tisch heute einmal mit einem kleinen Extra-Detail.",
  "W\303\274nsch heute jemandem einen richtig sch\303\266nen Tag.",
  "Schlie\303\237 den Tag mit einem kleinen L\303\244cheln \303\274ber dich selbst ab.",
  "Zeichne in 2 Minuten ein kleines K\303\274ken, Ei oder Bl\303\274mchen.",
  "Such 5 Gegenst\303\244nde in Pastellfarben in deiner Wohnung.",
  "Falte aus einem kleinen Zettel einen Vogel oder ein Herz.",
  "Schreib 3 W\303\266rter auf, die f\303\274r dich nach Fr\303\274hling klingen.",
  "Mach ein Foto von einem gelben oder wei\303\237en Gegenstand.",
  "Entwirf eine kleine Oster- oder Fr\303\274hlings-Deko f\303\274r deinen Tisch.",
  "Such dir 3 Lieder f\303\274r eine pers\303\266nliche Fr\303\274hlings-Playlist.",
  "Bemale oder beklebe ein Blatt Papier mit bunten Punkten.",
  "Probiere heute ein schnelles neues Rezept oder einen neuen Dip.",
  "Schreib einem lieben Menschen eine kleine digitale Gru\303\237karte.",
  "Finde heute drau\303\237en eine Form, die wie ein Ei aussieht.",
  "Bastel oder ordne ein kleines Eckchen sch\303\266n fr\303\274hlingshaft um.",
  "Mach ein h\303\274bsches Foto von deinem heutigen Lieblingssnack.",
  "Erfinde eine kleine niedliche Oster-Geschichte in 3 S\303\244tzen.",
  "Sortiere 5 alte Fotos aus und speichere dein Lieblingsbild.",
  "Probiere eine neue Kombination aus zwei Farben in deinem Outfit.",
  "Schreibe deinen Namen heute einmal richtig sch\303\266n geschwungen.",
  "Such eine kreative Idee f\303\274r das n\303\244chste Wochenende heraus.",
  "Gestalte heute dein Fr\303\274hst\303\274ck oder Snack-Teller besonders bunt.",
  "Finde 3 Dinge, die rund sind und dich zum L\303\244cheln bringen.",
  "Lerne ein neues kleines Wort oder eine niedliche Tier-Fakt.",
  "Mach eine kleine Skizze von dem, was du aus dem Fenster siehst.",
  "Stell 3 Lieblings-Gegenst\303\244nde h\303\274bsch nebeneinander aufs Regal.",
  "Such dir eine neue Farbe f\303\274r deinen EasterBuddy zum Testen aus.",
  "Notier eine kleine Bastel-, Koch- oder Backidee f\303\274rs n\303\244chste Mal.",
  "Mach ein fr\303\266hliches Foto mit deinem EasterBuddy am Schreibtisch.",
  "Schreib einen kleinen Reim \303\274ber ein K\303\274ken, Ei oder den Fr\303\274hling.",
  "Leg heute ein buntes Tuch oder Serviette als Fr\303\274hlings-Akzent hin.",
  "St\303\266bere 5 Minuten in sch\303\266nen Fr\303\274hlings- oder Naturbildern.",
  "Verstecke eine kleine liebe Notiz f\303\274r dein Zukunfts-Ich.",
  "Atme 1 Minute lang ruhig: 4 Sekunden ein, 6 Sekunden aus.",
  "Nenne 3 Dinge, f\303\274r die du heute einfach dankbar bist.",
  "Entspann bewusst deine Schultern und deinen Kiefer.",
  "R\303\244um eine winzige Fl\303\244che frei, die dir sofort Ruhe schenkt.",
  "Trink heute ein Glas Wasser ohne dabei aufs Handy zu schauen.",
  "Leg 5 Minuten lang die F\303\274\303\237e hoch und tu einfach nichts.",
  "Schreib eine Sorge auf ein Blatt und leg sie f\303\274r heute weg.",
  "Frag heute einen lieben Menschen ehrlich: Wie geht es dir?",
  "Mach abends 30 Minuten vor dem Schlafen das Handy auf lautlos.",
  "G\303\266nn dir heute eine kleine Pause, bevor du m\303\274de wirst.",
  "H\303\266r dir selbst kurz zu: Was brauche ich heute wirklich?",
  "Verzeih dir heute eine Kleinigkeit, die nicht perfekt lief.",
  "Z\303\274nde abends ein kleines warmes Licht oder eine Kerze an.",
  "Mach eine kurze Achtsamkeitsminute beim H\303\244ndewaschen mit warmem Wasser.",
  "Stell dir vor, dein Oster-K\303\274ken schickt dir gerade ganz viel Ruhe.",
  "Notiere eine St\303\244rke, die dir diese Woche geholfen hat.",
  "Genie\303\237 deine heutige Mahlzeit mit 3 ganz langsamen Bissen.",
  "Lass eine unwichtige Aufgabe heute ganz bewusst bis morgen warten.",
  "L\303\244chel dich heute einmal freundlich im Spiegel an.",
  "Schenk dir heute 10 Minuten Stille ohne Hintergrundger\303\244usch.",
  "Lies ein paar Seiten in einem Buch oder Magazin nur f\303\274r dich.",
  "Schreib eine nette Erinnerung auf, die dich sofort w\303\244rmt.",
  "Streich sanft \303\274ber deine H\303\244nde mit Handcreme als Mini-Pause.",
  "Atme beim Treppensteigen oder Gehen ruhig durch die Nase.",
  "Sortiere eine kleine Nerv-Sache vom Schreibtisch einfach weg.",
  "Mach dir bewusst: Kleine Schritte z\303\244hlen genauso viel wie gro\303\237e.",
  "G\303\266nn dir heute eine kleine Freude ganz ohne schlechtes Gewissen.",
  "Sprich heute besonders freundlich mit dir selbst.",
  "Sende einem lieben Menschen im Geiste gute Gedanken.",
  "Geh heute ein klein wenig fr\303\274her ins Bett oder ruhe dich aus.",
};

static const char * const Q_DAILY_EN[] PROGMEM = {
  "Open a window this morning and take 5 slow fresh breaths.",
  "Spot one blooming flower or colorful bud outside today.",
  "Walk for 15 minutes and listen closely to birdsong.",
  "Find a sunny spot and soak in 5 warm minutes of light.",
  "Snap a photo of a pretty green leaf or fresh twig.",
  "Count 3 different spring colors along your path today.",
  "Water a houseplant or mist its leaves lightly.",
  "Sit briefly on an outdoor bench with your phone tucked away.",
  "Pause once today just to look up at the clouds.",
  "Notice a neat pebble, leaf, or feather as a tiny keepsake.",
  "Take a calm little loop around the block after a meal.",
  "Take a whiff of fresh blossoms, grass, or crisp air.",
  "Watch a bird, bee, or drifting cloud for 2 quiet minutes.",
  "Step onto a balcony or doorway for a dose of fresh air.",
  "Take a tiny detour through a park or tree-lined street.",
  "Put one small fresh flower or green sprig in a glass.",
  "Keep an eye out for a butterfly or ladybug today.",
  "Take 10 easy minutes for a sunny light-boost walk.",
  "Catch a few minutes of sunset or pastel evening sky.",
  "Feel the breeze on your face and let yourself smile.",
  "Snap a sky photo in your favorite color of the day.",
  "Spot one tiny sign of spring and pause to appreciate it.",
  "Reach both arms toward the sky for a big lazy stretch.",
  "Find a peaceful grassy patch or quiet outdoor corner.",
  "Listen to pure outdoor sounds for 3 minutes instead of audio.",
  "Add 500 relaxed extra steps to your day.",
  "Notice one favorite tree along your route today.",
  "Take a close look at one tiny plant or petal today.",
  "Peek out tonight to spot the moon or earliest stars.",
  "Air out your room for 10 crisp minutes this evening.",
  "Smile warmly at the first person you see today.",
  "Treat yourself to a cool glass of water with lemon.",
  "Hum or whistle a cheerful little tune today.",
  "Give someone one small, honest compliment today.",
  "Take a 5-minute dance break to your happiest song.",
  "Sip your coffee or tea slowly without multitasking.",
  "Send a quick warm hello to someone you care about.",
  "Write down one tiny thing that made you chuckle today.",
  "Have one lighthearted laugh over a small moment today.",
  "Fix yourself a colorful bowl of fruit or a fun snack.",
  "Snap a playful selfie or a cute photo of an animal.",
  "Watch a quick cute chick or animal clip for a grin.",
  "Say an extra-warm thank you to someone today.",
  "Spend 3 minutes brightening up your desk or table.",
  "Play a song that instantly feels like bright sunshine.",
  "Carve out 10 peaceful minutes for a favorite hobby.",
  "Give your eyes a short screen-free break today.",
  "Try a fresh tea flavor, spritzer, or fruit mix.",
  "Tell yourself softly: I am doing pretty well today.",
  "Wear one piece of clothing in a cheerful color today.",
  "Text a sweet spring snapshot to a friend or loved one.",
  "Pick one gentle quote or uplifting thought for today.",
  "Do 10 easy jumping jacks or a quick energy stretch.",
  "Recall one genuinely funny moment from last year.",
  "Walk at a slightly calmer, unhurried pace today.",
  "Pet an animal or wrap up in a soft cozy blanket.",
  "Watch a tiny clip guaranteed to lift your mood.",
  "Add one small cheerful touch to your meal setup today.",
  "Wish someone a genuinely lovely day today.",
  "End the day with one quiet smile for yourself.",
  "Doodle a tiny chick, egg, or flower in 2 quick minutes.",
  "Spot 5 pastel-colored items around your home today.",
  "Fold a scrap of paper into a tiny heart or little bird.",
  "Write down 3 words that sound like spring to you.",
  "Snap a photo of something sunny yellow or crisp white.",
  "Arrange a tiny spring or Easter touch on your desk.",
  "Pick 3 songs to start a happy spring playlist.",
  "Decorate a scrap of paper with cheerful colorful dots.",
  "Try one simple new recipe, topping, or dip today.",
  "Send a quick cheerful digital greeting card to someone.",
  "Spot one egg-shaped object outdoors or at home today.",
  "Refresh one tiny corner with bright spring vibes.",
  "Take a cute photo of your favorite snack today.",
  "Make up a tiny 3-sentence story about a brave chick.",
  "Pick one favorite older photo from your gallery to revisit.",
  "Pair two fun fresh colors in today's outfit.",
  "Write your name in your prettiest curly handwriting.",
  "Save one creative idea for your next free weekend.",
  "Plate today's breakfast or snack extra colorful.",
  "Notice 3 cute round things that make you smile.",
  "Learn one fun little animal fact about birds or chicks.",
  "Quick-sketch the view right outside your window.",
  "Style 3 favorite little items nicely on your shelf.",
  "Test a brand-new pastel eye color on your EasterBuddy.",
  "Jot down one baking, cooking, or craft idea to try soon.",
  "Snap a cheerful desk photo with your EasterBuddy.",
  "Write a goofy tiny rhyme about eggs, chicks, or spring.",
  "Add one colorful napkin or cloth accent to your table.",
  "Browse 5 minutes of uplifting spring or nature photos.",
  "Hide one kind tiny note for your future self to find.",
  "Breathe calmly for 1 minute: 4 seconds in, 6 seconds out.",
  "Name 3 small things you feel grateful for today.",
  "Drop your shoulders and unclench your jaw right now.",
  "Clear one tiny surface to invite instant calm.",
  "Drink one full glass of water without checking any screen.",
  "Put your feet up for 5 minutes and do nothing at all.",
  "Jot one worry on paper and gently set it aside today.",
  "Ask someone you care about sincerely: how are you really?",
  "Silence your phone 30 minutes before sleep tonight.",
  "Take a quick breather before you start feeling drained.",
  "Check in softly: what do I truly need most today?",
  "Forgive yourself for one small imperfect thing today.",
  "Switch on a warm little lamp or candle this evening.",
  "Enjoy warm water mindfully for 20 seconds washing your hands.",
  "Imagine your tiny chick sending you warm sunny calm.",
  "Write down one strength that helped you out this week.",
  "Savor the first 3 bites of your meal slowly today.",
  "Let one non-urgent task wait calmly until tomorrow.",
  "Give yourself one friendly smile in the mirror today.",
  "Sit in 10 minutes of peaceful quiet with no background noise.",
  "Read a few relaxed pages purely for your own joy.",
  "Write down one warm memory that comforts you instantly.",
  "Use hand cream slowly for a soothing 1-minute reset.",
  "Take slow nose breaths while climbing stairs or walking.",
  "Tuck one small clutter item neatly off your desk.",
  "Remind yourself: tiny steps count just as much as big ones.",
  "Enjoy one tiny guilt-free treat today.",
  "Speak to yourself with extra gentleness today.",
  "Silently send warm wishes to someone you love.",
  "Head to bed a tiny bit earlier or rest calmly tonight.",
};

static const char * const Q_WEEKLY_DE[] PROGMEM = {
  "Mach diese Woche einen langen 45-Minuten-Fr\303\274hlingsspaziergang.",
  "Hol dir einen kleinen bunten Blumenstrau\303\237 oder ein Pfl\303\244nzchen.",
  "Backe etwas Leckeres (z. B. Muffins, Kekse oder Hefezopf).",
  "Veranstalte ein ganz gem\303\274tliches Wochenend-Fr\303\274hst\303\274ck.",
  "Besuch ein Caf\303\251, einen Markt oder eine sch\303\266ne Parkanlage.",
  "Gestalte eine kleine bunte Deko-Ecke f\303\274r dein Zuhause.",
  "Schick jemandem eine echte kleine Nachricht oder Postkarte.",
  "Entdecke eine neue Spazier- oder Fahrradroute in deiner N\303\244he.",
  "Mach einen kleinen Foto-Spaziergang und suche 5 helle Motive.",
  "G\303\266nn dir einen kompletten Nachmittag ohne Wecker und Druck.",
  "Probiere ein frisches Fr\303\274hlings-Rezept mit Kr\303\244utern oder Obst.",
  "R\303\244um eine Schublade oder ein Regal aus und schaffe frische Luft.",
  "Triff oder ruf einen lieben Menschen an, den du vermisst.",
  "Verbringe eine Stunde drau\303\237en nur mit Sonne, Tee oder Buch.",
  "Lerne eine kleine neue kreative Sache (Falten, Malen, Backen).",
  "Mach eine digitale Mini-Pause f\303\274r einen ganzen halben Tag.",
  "Schreib 5 Highlights dieser Woche auf kleine Zettel.",
  "Pflanze Kr\303\244uter, Kresse oder Blumensamen in ein T\303\266pfchen.",
  "Besuch einen kleinen Laden, eine Buchhandlung oder einen Park.",
  "Leg eine fr\303\266hliche Fr\303\274hlings-Playlist mit 10 Liedern an.",
  "G\303\266nn dir ein sch\303\266nes DIY- oder Bastelst\303\274ndchen mit Musik.",
  "F\303\274hre ein kleines Picknick auf dem Balkon oder Teppich durch.",
  "Schau abends bewusst nach den Sternen oder dem Sonnenuntergang.",
  "Feiere einen kleinen pers\303\266nlichen Erfolg aus dieser Woche.",
};

static const char * const Q_WEEKLY_EN[] PROGMEM = {
  "Take a relaxed 45-minute spring walk this week.",
  "Pick up a cheerful mini bouquet or a tiny potted plant.",
  "Bake something yummy like muffins, cookies, or sweet bread.",
  "Treat yourself to a slow, cozy weekend breakfast.",
  "Visit a local cafe, market, or sunny park nearby.",
  "Refresh one small corner at home with bright decor.",
  "Send a real note or postcard to someone special.",
  "Explore one brand-new walking or biking path nearby.",
  "Take a mini photo walk looking for 5 bright subjects.",
  "Enjoy one lazy afternoon with zero alarms or rush.",
  "Cook a fresh recipe featuring herbs, greens, or fruit.",
  "Clear out one drawer or shelf for fresh breathing room.",
  "Call or meet up with someone warm you have missed.",
  "Spend one sunny hour outdoors with tea or a good book.",
  "Learn one tiny creative trick like origami or doodling.",
  "Take a calming half-day break from social feeds.",
  "Jot down 5 happy highlights from this week on paper.",
  "Plant herbs, cress, or flower seeds in a tiny pot.",
  "Browse a cozy local shop, bookstore, or park garden.",
  "Build a happy 10-song spring feel-good playlist.",
  "Spend a fun hour crafting or tinkering to soft music.",
  "Host a cute mini picnic on a rug or balcony.",
  "Catch one vivid sunset or clear starry night sky.",
  "Celebrate one small personal win from this week.",
};

static const char * const Q_MONTHLY_DE[] PROGMEM = {
  "Mach einen kleinen Tagesausflug an einen neuen, sch\303\266nen Ort.",
  "W\303\244hle dein sch\303\266nstes Foto des Monats und heb es gut auf.",
  "Probier eine Sache aus, die du schon lange testen wolltest.",
  "Mach jemandem eine unerwartete kleine Freude ganz ohne Anlass.",
  "G\303\266nn dir einen kompletten Wohlf\303\274hl- und Ruhetag nur f\303\274r dich.",
  "Besuch ein Museum, eine Ausstellung, einen Park oder ein Konzert.",
  "Richte dir eine kleine gem\303\274tliche Lieblingsecke neu her.",
  "Triff einen lieben Menschen f\303\274r ein ausgiebiges Gespr\303\244ch.",
  "Entdecke ein neues Lieblingsrezept oder Caf\303\251 in deiner N\303\244he.",
  "Sortiere drei Dinge aus, die du nicht mehr brauchst.",
  "Schreib 3 Ziele oder W\303\274nsche f\303\274r den n\303\244chsten Monat auf.",
  "Blick zur\303\274ck und feiere deine 3 sch\303\266nsten Momente des Monats.",
};

static const char * const Q_MONTHLY_EN[] PROGMEM = {
  "Take a relaxed day trip to a pretty new spot.",
  "Pick your favorite photo of the month and save it.",
  "Try one small thing you have wanted to test for ages.",
  "Surprise someone with a small kind gesture just because.",
  "Take one full calm recharge day purely for yourself.",
  "Visit a museum, garden, show, or live concert.",
  "Refresh one tiny cozy favorite corner at home.",
  "Meet up with a loved one for a long relaxed chat.",
  "Discover one new favorite recipe or cafe nearby.",
  "Declutter three items you no longer need or use.",
  "Jot down 3 gentle wishes or goals for next month.",
  "Look back and celebrate your top 3 moments of the month.",
};

static const int Q_DAILY_N   = sizeof(Q_DAILY_DE)   / sizeof(Q_DAILY_DE[0]);
static const int Q_WEEKLY_N  = sizeof(Q_WEEKLY_DE)  / sizeof(Q_WEEKLY_DE[0]);
static const int Q_MONTHLY_N = sizeof(Q_MONTHLY_DE) / sizeof(Q_MONTHLY_DE[0]);

// ---------------------------------------------------- AB HIER ERST FUNKTIONEN (Arduino Prototyp-Sicherheit!)
static inline const char *tr(const char *de, const char *en) {
  return (lang == 1) ? en : de;
}
static bool hasValidTime() {
  return time(nullptr) > 1700000000;
}
static bool getLocalTm(struct tm &ti) {
  if (!hasValidTime()) return false;
  time_t t = time(nullptr);
  localtime_r(&t, &ti);
  return true;
}
static int32_t todayDateKey() {
  struct tm ti;
  if (!getLocalTm(ti)) return 0;
  return (ti.tm_year + 1900) * 10000 + (ti.tm_mon + 1) * 100 + ti.tm_mday;
}
static uint32_t localDaySerial(const struct tm &ti) {
  int y = ti.tm_year + 1900, m = ti.tm_mon + 1, d = ti.tm_mday;
  y -= (m <= 2);
  int era = (y >= 0 ? y : y - 399) / 400;
  int yoe = y - era * 400;
  int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return (uint32_t)(era * 146097 + doe - 719468);
}
static int32_t weekPeriodKey() {
  struct tm ti;
  if (!getLocalTm(ti)) return 0;
  int wd = (ti.tm_wday == 0) ? 7 : ti.tm_wday;
  return (int32_t)localDaySerial(ti) - (wd - 1);
}
static int32_t monthPeriodKey() {
  struct tm ti;
  if (!getLocalTm(ti)) return 0;
  return (ti.tm_year + 1900) * 100 + (ti.tm_mon + 1);
}
static int isoWeekNumber(const struct tm &ti) {
  int wd = (ti.tm_wday == 0) ? 7 : ti.tm_wday;
  int w = (ti.tm_yday + 1 - wd + 10) / 7;
  if (w < 1) return 52;
  if (w > 52) return 52;
  return w;
}

// ---------------------------------------------------- Geraete-Seed & Mischen
static uint32_t hashMix32(uint32_t x) {
  x ^= x >> 16; x *= 0x7FEB352Du;
  x ^= x >> 15; x *= 0x846CA68Bu;
  x ^= x >> 16; return x;
}
static uint32_t myDeviceSeed() {
  uint64_t m = ESP.getEfuseMac();
  return hashMix32((uint32_t)(m & 0xFFFFFFFFULL) ^ (uint32_t)(m >> 32) ^ 0xE57E2026u);
}
static uint32_t permPick(uint32_t idx, uint32_t n, uint32_t seed, uint32_t salt) {
  if (n <= 1) return 0;
  uint32_t cycle = idx / n, pos = idx % n;
  uint32_t step = (hashMix32(seed ^ (cycle * 0x9E3779B9u) ^ salt) % (n - 1)) + 1;
  while (true) {
    uint32_t a = step, b = n;
    while (b != 0) { uint32_t t = a % b; a = b; b = t; }
    if (a == 1) break;
    step++; if (step >= n) step = 1;
  }
  uint32_t off = hashMix32(seed ^ (cycle * 0x85EBCA6Bu) ^ (salt * 131u)) % n;
  return (off + pos * step) % n;
}

// ---------------------------------------------------- Farben, Level & Extras
static uint8_t questLevel() {
  for (int i = LVL_N - 1; i >= 0; i--) if (qXp >= LVL_XP[i]) return (uint8_t)(i + 1);
  return 1;
}
static bool isSpecColUnlocked(uint8_t c) {
  if (c < SPEC_COL_BASE || c >= SPEC_COL_BASE + SPEC_COL_N) return false;
  return questLevel() >= SPEC_COL_REQ[c - SPEC_COL_BASE];
}
static bool isAccUnlocked(uint8_t a) {
  if (a >= ACC_N) return false;
  return questLevel() >= ACC_REQ_LVL[a];
}
static uint8_t nextUnlockedColor(uint8_t curCol) {
  int total = SPEC_COL_BASE + SPEC_COL_N;
  for (int step = 1; step <= total; step++) {
    uint8_t cand = (uint8_t)((curCol + step) % total);
    if (cand < PAL_N || isSpecColUnlocked(cand)) return cand;
  }
  return 0;
}
static uint8_t nextUnlockedAcc(uint8_t curAcc) {
  for (int step = 1; step <= ACC_N; step++) {
    uint8_t cand = (uint8_t)((curAcc + step) % ACC_N);
    if (isAccUnlocked(cand)) return cand;
  }
  return 0;
}
static const char *colLabel() {
  if (colIdx < PAL_N) return tr(PAL_NAMES_DE[colIdx], PAL_NAMES_EN[colIdx]);
  int si = colIdx - SPEC_COL_BASE;
  if (si >= 0 && si < SPEC_COL_N) return tr(SPEC_COL_NAMES_DE[si], SPEC_COL_NAMES_EN[si]);
  return tr(PAL_NAMES_DE[0], PAL_NAMES_EN[0]);
}
static Rgb lerpRgb(Rgb a, Rgb b, float t) {
  t = constrain(t, 0.0f, 1.0f);
  return {
    (uint8_t)roundf(a.r + (b.r - a.r) * t),
    (uint8_t)roundf(a.g + (b.g - a.g) * t),
    (uint8_t)roundf(a.b + (b.b - a.b) * t),
  };
}
static Rgb pastelRainbowRgb(uint32_t ms) {
  float h = fmodf(ms * 0.00018f, 1.0f) * 6.0f;
  int i = (int)floorf(h);
  float f = h - i, q = 1.0f - f, r = 1, g = 1, b = 1;
  switch (i % 6) {
    case 0: r = 1; g = f; b = 0; break;
    case 1: r = q; g = 1; b = 0; break;
    case 2: r = 0; g = 1; b = f; break;
    case 3: r = 0; g = q; b = 1; break;
    case 4: r = f; g = 0; b = 1; break;
    default: r = 1; g = 0; b = q; break;
  }
  return {(uint8_t)(135 + r * 120), (uint8_t)(135 + g * 120), (uint8_t)(135 + b * 120)};
}
static Rgb eyeRgb() {
  if (colIdx == SPEC_COL_BASE && isSpecColUnlocked(colIdx)) {  // Oster-Mix
    float s = 0.5f + 0.5f * sinf(millis() * 0.0022f);
    return lerpRgb({95, 232, 255}, {255, 224, 130}, s);
  }
  if (colIdx == SPEC_COL_BASE + 1 && isSpecColUnlocked(colIdx)) {  // Fruehlingswiese
    float s = 0.5f + 0.5f * sinf(millis() * 0.0020f);
    return lerpRgb({105, 240, 145}, {255, 232, 110}, s);
  }
  if (colIdx == SPEC_COL_BASE + 2 && isSpecColUnlocked(colIdx)) {  // Regenbogen
    return pastelRainbowRgb(millis());
  }
  if (colIdx >= PAL_N) return PALETTE[0];
  return PALETTE[colIdx];
}
static uint16_t eyeColor() {
  Rgb c = eyeRgb();
  return gfx->color565(c.r, c.g, c.b);
}
static uint16_t archGradColor(float t) {  // Exakter Foto-Verlauf fuer die Pastell-Boegen!
  if (colIdx == 0) {
    Rgb cyan = {78, 228, 255};
    Rgb mint = {206, 252, 228};
    Rgb cream = {255, 238, 152};
    Rgb c = (t < 0.5f) ? lerpRgb(cyan, mint, t * 2.0f) : lerpRgb(mint, cream, (t - 0.5f) * 2.0f);
    return gfx->color565(c.r, c.g, c.b);
  }
  return eyeColor();
}

// ---------------------------------------------------- Zeichen-Helfer & Umlaut-Font
static void fEll(int cx, int cy, int rx, int ry, uint16_t c) {
  if (rx < 1 || ry < 1) return;
  gfx->fillEllipse(cx, cy, rx, ry, c);
}
static void fCirc(int cx, int cy, int r, uint16_t c) {
  if (r < 1) return;
  gfx->fillCircle(cx, cy, r, c);
}
static void fTri(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c) {
  gfx->fillTriangle(x0, y0, x1, y1, x2, y2, c);
}
static void fRect(int x0, int y0, int x1, int y1, uint16_t c) {
  gfx->fillRect(min(x0, x1), min(y0, y1), abs(x1 - x0) + 1, abs(y1 - y0) + 1, c);
}
static void fLine(int x0, int y0, int x1, int y1, int t, uint16_t c) {
  float dx = x1 - x0, dy = y1 - y0;
  float L = sqrtf(dx * dx + dy * dy);
  if (L < 1) { fCirc(x0, y0, max(1, t / 2), c); return; }
  float nx = -dy / L * t / 2, ny = dx / L * t / 2;
  fTri(x0 + nx, y0 + ny, x0 - nx, y0 - ny, x1 + nx, y1 + ny, c);
  fTri(x1 + nx, y1 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny, c);
  fCirc(x0, y0, max(1, t / 2), c);
  fCirc(x1, y1, max(1, t / 2), c);
}
static void fArc(int cx, int cy, int rx, int ry, float a0, float a1, int t, uint16_t c) {
  int steps = 20;
  int px = cx + (int)(cosf(a0) * rx);
  int py = cy + (int)(sinf(a0) * ry);
  for (int i = 1; i <= steps; i++) {
    float a = a0 + (a1 - a0) * i / steps;
    int nx = cx + (int)(cosf(a) * rx);
    int ny = cy + (int)(sinf(a) * ry);
    fLine(px, py, nx, ny, t, c);
    px = nx; py = ny;
  }
}
static void fHeart(int cx, int cy, float s, uint16_t c) {
  int r = max(2, (int)roundf(s * 0.50f));
  int dx = (int)roundf(s * 0.44f);
  int ly = cy - (int)roundf(s * 0.24f);
  fCirc(cx - dx, ly, r, c);
  fCirc(cx + dx, ly, r, c);
  fTri(cx - (int)roundf(s * 0.94f), cy - (int)roundf(s * 0.04f),
       cx + (int)roundf(s * 0.94f), cy - (int)roundf(s * 0.04f),
       cx, cy + (int)roundf(s * 0.92f), c);
  fCirc(cx, cy - (int)roundf(s * 0.08f), max(2, (int)roundf(s * 0.28f)), c);
  fCirc(cx - (int)roundf(s * 0.48f), cy - (int)roundf(s * 0.34f), max(2, (int)roundf(s * 0.14f)), COL_WHITE);
}
static void fSparkle4(int cx, int cy, int r, uint16_t c) {
  int w = max(2, r / 4);
  fTri(cx, cy - r, cx + w, cy, cx - w, cy, c);
  fTri(cx, cy + r, cx + w, cy, cx - w, cy, c);
  fTri(cx - r, cy, cx, cy - w, cx, cy + w, c);
  fTri(cx + r, cy, cx, cy - w, cx, cy + w, c);
}
static void fStar(int cx, int cy, float R, uint16_t c) {
  int px[10], py[10];
  float r = R * 0.45f;
  for (int i = 0; i < 10; i++) {
    float a = -PI / 2 + i * PI / 5;
    float rad = (i % 2 == 0) ? R : r;
    px[i] = cx + (int)(cosf(a) * rad);
    py[i] = cy + (int)(sinf(a) * rad);
  }
  for (int i = 0; i < 10; i++) fTri(cx, cy, px[i], py[i], px[(i + 1) % 10], py[(i + 1) % 10], c);
}
static const uint8_t UMLAUT_5X7[7][5] PROGMEM = {
  {0x20, 0x55, 0x54, 0x55, 0x78},  // ae
  {0x38, 0x45, 0x44, 0x45, 0x38},  // oe
  {0x3C, 0x41, 0x40, 0x21, 0x7C},  // ue
  {0x70, 0x29, 0x24, 0x29, 0x70},  // Ae
  {0x38, 0x45, 0x44, 0x45, 0x38},  // Oe
  {0x3C, 0x41, 0x40, 0x41, 0x3C},  // Ue
  {0x7E, 0x01, 0x49, 0x4D, 0x32},  // ss
};
static int umlautGlyphIdx(uint8_t b2) {
  switch (b2) {
    case 0xA4: return 0;
    case 0xB6: return 1;
    case 0xBC: return 2;
    case 0x84: return 3;
    case 0x96: return 4;
    case 0x9C: return 5;
    case 0x9F: return 6;
    default: return -1;
  }
}
static int textVisualLen(const char *s) {
  if (!s) return 0;
  int len = 0;
  const uint8_t *p = (const uint8_t *)s;
  while (*p) {
    if (p[0] == 0xC3 && p[1] != 0 && umlautGlyphIdx(p[1]) >= 0) p += 2;
    else if ((p[0] & 0xC0) == 0x80) { p++; continue; }
    else p++;
    len++;
  }
  return len;
}
static void drawUmlautGlyph(int x, int y, uint8_t gi, int sz, uint16_t col) {
  if (gi >= 7) return;
  for (int cx = 0; cx < 5; cx++) {
    uint8_t bits = pgm_read_byte(&UMLAUT_5X7[gi][cx]);
    for (int cy = 0; cy < 7; cy++) if ((bits >> cy) & 1) gfx->fillRect(x + cx * sz, y + cy * sz, sz, sz, col);
  }
}
static void drawTextDE(int x, int y, const char *s, int sz, uint16_t col) {
  if (!s) return;
  int curX = x;
  const uint8_t *p = (const uint8_t *)s;
  gfx->setTextSize(sz); gfx->setTextColor(col);
  while (*p) {
    if (p[0] == 0xC3 && p[1] != 0) {
      int gi = umlautGlyphIdx(p[1]);
      if (gi >= 0) { drawUmlautGlyph(curX, y, (uint8_t)gi, sz, col); curX += 6 * sz; p += 2; continue; }
    }
    gfx->setCursor(curX, y); gfx->write(*p); curX += 6 * sz; p++;
  }
}
static void drawCentered(const char *s, int size, int y, uint16_t col) {
  drawTextDE(CX - (textVisualLen(s) * 6 * size) / 2, y, s, size, col);
}
static void drawWrappedAt(const char *s, int size, uint16_t col, int maxc, int centerY, int maxLines = 8) {
  String lines[8]; if (maxLines > 8) maxLines = 8;
  int n = 0;
  String cur_ = "", word = "";
  String t = String(s) + " ";
  for (unsigned i = 0; i < t.length(); i++) {
    char c = t[i];
    if (c != ' ') { word += c; continue; }
    while (textVisualLen(word.c_str()) > maxc) {
      if (cur_.length()) { if (n < maxLines) lines[n++] = cur_; cur_ = ""; }
      int cut = min((int)word.length(), maxc);
      if (n < maxLines) lines[n++] = word.substring(0, cut);
      word = word.substring(cut);
    }
    int cl = textVisualLen(cur_.c_str()), wl = textVisualLen(word.c_str());
    if (cl + wl + (cl ? 1 : 0) > maxc && cl > 0) { if (n < maxLines) lines[n++] = cur_; cur_ = word; }
    else if (word.length()) cur_ += (cur_.length() ? " " : "") + word;
    word = "";
  }
  if (cur_.length() && n < maxLines) lines[n++] = cur_;
  int lh = size * 8 + 8;
  int y = centerY - (n * lh) / 2;
  for (int i = 0; i < n; i++) drawCentered(lines[i].c_str(), size, y + i * lh, col);
}
static void drawBtn(int x, int y, int w, int h, uint16_t fill, uint16_t border, const char *label, int txtSize, uint16_t txtCol) {
  gfx->fillRoundRect(x, y, w, h, 10, fill);
  gfx->drawRoundRect(x, y, w, h, 10, border);
  drawTextDE(x + (w - textVisualLen(label) * 6 * txtSize) / 2, y + (h - 8 * txtSize) / 2, label, txtSize, txtCol);
}
static void drawTwoLineBtn(int x, int y, int w, int h, uint16_t fill, uint16_t border, const char *top, const char *bot) {
  gfx->fillRoundRect(x, y, w, h, 10, fill);
  gfx->drawRoundRect(x, y, w, h, 10, border);
  drawTextDE(x + (w - textVisualLen(top) * 6) / 2, y + 10, top, 1, gfx->color565(200, 210, 200));
  int bsz = (textVisualLen(bot) * 12 <= w - 12) ? 2 : 1;
  drawTextDE(x + (w - textVisualLen(bot) * 6 * bsz) / 2, y + (bsz == 2 ? 28 : 32), bot, bsz, COL_WHITE);
}
static bool hitRect(int px, int py, int x, int y, int w, int h) {
  return px >= x && px < (x + w) && py >= y && py < (y + h);
}
static void drawPageDots(int activeIdx) {
  int gap = 16, startX = CX - ((MAIN_PAGE_N - 1) * gap) / 2;
  for (int i = 0; i < MAIN_PAGE_N; i++) {
    fCirc(startX + i * gap, 424, (i == activeIdx) ? 4 : 3, (i == activeIdx) ? eyeColor() : gfx->color565(75, 80, 78));
  }
}

// ---------------------------------------------------- Quests & Erfolge
static void syncQuestPeriods() {
  if (!hasValidTime()) return;
  int32_t td = todayDateKey(), wk = weekPeriodKey(), mo = monthPeriodKey();
  if (td != qLastD) {
    qLastD = td; qDailyDoneMask = 0; qSkipD[0] = qSkipD[1] = qSkipD[2] = 0;
    prefs.putInt("qlD", qLastD); prefs.putUChar("qdm", 0);
    prefs.putUChar("qs0", 0); prefs.putUChar("qs1", 0); prefs.putUChar("qs2", 0);
  }
  if (wk != qLastW) {
    qLastW = wk; qWeeklyDone = 0; qSkipW = 0;
    prefs.putInt("qlW", qLastW); prefs.putUChar("qwd", 0); prefs.putUChar("qsw", 0);
  }
  if (mo != qLastM) {
    qLastM = mo; qMonthlyDone = 0; qSkipM = 0;
    prefs.putInt("qlM", qLastM); prefs.putUChar("qmd", 0); prefs.putUChar("qsm", 0);
  }
}
static void loadState() {
  qXp = prefs.getUInt("qxp", 0);
  qDoneD = prefs.getUShort("qnd", 0);
  qDoneW = prefs.getUShort("qnw", 0);
  qDoneM = prefs.getUShort("qnm", 0);
  qChirps = prefs.getUShort("qch", 0);
  qStreak = prefs.getUShort("qst", 0);
  qAchBits = prefs.getUShort("qab", 0);
  qDailyDoneMask = prefs.getUChar("qdm", 0);
  qWeeklyDone = prefs.getUChar("qwd", 0);
  qMonthlyDone = prefs.getUChar("qmd", 0);
  qLastD = prefs.getInt("qlD", 0);
  qLastW = prefs.getInt("qlW", 0);
  qLastM = prefs.getInt("qlM", 0);
  qLastActiveDay = prefs.getInt("qlA", 0);
  qOffD = prefs.getUShort("qod", 0);
  qOffW = prefs.getUShort("qow", 0);
  qOffM = prefs.getUShort("qom", 0);
  qSkipD[0] = prefs.getUChar("qs0", 0);
  qSkipD[1] = prefs.getUChar("qs1", 0);
  qSkipD[2] = prefs.getUChar("qs2", 0);
  qSkipW = prefs.getUChar("qsw", 0);
  qSkipM = prefs.getUChar("qsm", 0);
}
static int achUnlockedCount() {
  int c = 0;
  for (int i = 0; i < ACH_N; i++) if (qAchBits & (1u << i)) c++;
  return c;
}
static uint16_t checkNewAchievements() {
  uint16_t newly = 0;
  uint32_t total = (uint32_t)qDoneD + qDoneW + qDoneM;
  uint8_t lvl = questLevel();
  bool cond[ACH_N] = {
    (total >= 1),
    (qChirps >= 10),
    ((qDailyDoneMask & 0x07) == 0x07),
    (qDoneW >= 1),
    (qDoneM >= 1),
    (total >= 5),
    (total >= 15),
    (total >= 30),
    (qStreak >= 3),
    (qStreak >= 7),
    (lvl >= 5),
    (lvl >= 10 || total >= 50),
  };
  for (int i = 0; i < ACH_N; i++) {
    uint16_t bit = (uint16_t)(1u << i);
    if (cond[i] && !(qAchBits & bit)) { qAchBits |= bit; newly |= bit; }
  }
  if (newly) prefs.putUShort("qab", qAchBits);
  return newly;
}
static bool isSlotDone(uint8_t kind, uint8_t slot) {
  syncQuestPeriods();
  if (kind == 0) return (qDailyDoneMask & (1u << slot)) != 0;
  if (kind == 1) return qWeeklyDone != 0;
  return qMonthlyDone != 0;
}
static uint8_t dailyDoneCount() {
  return (uint8_t)(((qDailyDoneMask & 1) ? 1 : 0) + ((qDailyDoneMask & 2) ? 1 : 0) + ((qDailyDoneMask & 4) ? 1 : 0));
}
static const char *questText(uint8_t kind, uint8_t slot) {
  uint32_t seed = myDeviceSeed();
  if (kind == 0) {
    uint32_t seq = qOffD;
    if (hasValidTime()) { struct tm ti; getLocalTm(ti); seq = localDaySerial(ti); }
    uint32_t cat = permPick((seq * 3u + slot) % 4u, 4u, seed, 0x31u);
    uint32_t inCat = permPick(seq + slot * 7u + qSkipD[slot], 30u, seed, 0x100u + cat);
    uint32_t qi = cat * 30u + inCat;
    return tr(Q_DAILY_DE[qi], Q_DAILY_EN[qi]);
  }
  if (kind == 1) {
    uint32_t seq = qOffW + qSkipW;
    if (hasValidTime()) { struct tm ti; getLocalTm(ti); seq = (localDaySerial(ti) + 3u) / 7u + qSkipW; }
    uint32_t qi = permPick(seq, Q_WEEKLY_N, seed, 0x200u);
    return tr(Q_WEEKLY_DE[qi], Q_WEEKLY_EN[qi]);
  }
  uint32_t seq = qOffM + qSkipM;
  if (hasValidTime()) { struct tm ti; getLocalTm(ti); seq = (uint32_t)((ti.tm_year + 1900) * 12 + ti.tm_mon) + qSkipM; }
  uint32_t qi = permPick(seq, Q_MONTHLY_N, seed, 0x300u);
  return tr(Q_MONTHLY_DE[qi], Q_MONTHLY_EN[qi]);
}
static void completeQuest(uint8_t kind, uint8_t slot, uint32_t now) {
  if (isSlotDone(kind, slot)) return;
  uint8_t oldLvl = questLevel();
  uint16_t gain = (kind == 0) ? 20 : ((kind == 1) ? 50 : 100);
  if (kind == 0) { qDailyDoneMask |= (uint8_t)(1u << slot); qDoneD++; prefs.putUChar("qdm", qDailyDoneMask); prefs.putUShort("qnd", qDoneD); }
  else if (kind == 1) { qWeeklyDone = 1; qDoneW++; prefs.putUChar("qwd", 1); prefs.putUShort("qnw", qDoneW); }
  else { qMonthlyDone = 1; qDoneM++; prefs.putUChar("qmd", 1); prefs.putUShort("qnm", qDoneM); }
  int32_t dayKey = hasValidTime() ? todayDateKey() : (int32_t)(qOffD + 1);
  if (dayKey != qLastActiveDay) { qLastActiveDay = dayKey; qStreak++; prefs.putInt("qlA", qLastActiveDay); prefs.putUShort("qst", qStreak); }
  qXp += gain; prefs.putUInt("qxp", qXp);
  uint8_t newLvl = questLevel();
  uint16_t newly = checkNewAchievements();
  questCelebXp = gain; questCelebOldLvl = oldLvl; questCelebNewLvl = newLvl;
  questCelebNote[0] = 0; questCelebAch[0] = 0;
  if (newLvl > oldLvl) {
    if (newLvl == 2) snprintf(questCelebNote, sizeof(questCelebNote), "%s", tr("NEU: Eierschale & Oster-Mix!", "NEW: Eggshell & Easter Mix!"));
    else if (newLvl == 3) snprintf(questCelebNote, sizeof(questCelebNote), "%s", tr("NEU: Hasenohren-Extra!", "NEW: Bunny Ears Extra!"));
    else if (newLvl == 4) snprintf(questCelebNote, sizeof(questCelebNote), "%s", tr("NEU: Blumen & Wiese!", "NEW: Flowers & Meadow!"));
    else if (newLvl == 5) snprintf(questCelebNote, sizeof(questCelebNote), "%s", tr("NEU: Schmetterling!", "NEW: Butterfly Extra!"));
    else if (newLvl == 6) snprintf(questCelebNote, sizeof(questCelebNote), "%s", tr("NEU: Regenbogen-Farbe!", "NEW: Rainbow Color!"));
    else if (newLvl == 7) snprintf(questCelebNote, sizeof(questCelebNote), "%s", tr("NEU: Gold-Krone!", "NEW: Golden Crown!"));
    else snprintf(questCelebNote, sizeof(questCelebNote), tr("NEUES LEVEL %d!", "NEW LEVEL %d!"), (int)newLvl);
  }
  if (newly) {
    for (int i = 0; i < ACH_N; i++) {
      if (newly & (1u << i)) { snprintf(questCelebAch, sizeof(questCelebAch), tr("ERFOLG: %s", "UNLOCKED: %s"), tr(ACH_DEFS_DE[i].title, ACH_DEFS_EN[i].title)); break; }
    }
  }
  questCelebUntil = now + 4200;
  if (emotionsOn && !lowBattMode) {
    cur = E_HAPPY; nxt = fotoDefault ? E_HAPPY : E_NEUTRAL; swapPending = false; blinking = false; lid = 1.0f; exprUntil = now + 4000;
  }
}

// ---------------------------------------------------- Kueken-Gesicht (Foto-Look + Offene Augen + Schnabel!)
static inline int sc(float v, float scale) { return max(1, (int)roundf(v * scale)); }

static void drawClosedSlit(int ex, int ey, int rx, uint16_t c) {
  int hr = 2, len = max(4, rx - hr);
  fRect(ex - len, ey - hr, ex + len, ey + hr, c);
  fCirc(ex - len, ey, hr, c);
  fCirc(ex + len, ey, hr, c);
}
static void drawClassicEye(int ex, int ey, int rx, int ry, uint8_t shape, uint16_t c, float lidVal) {
  float effLid = constrain(lidVal, 0.0f, 1.0f);
  int rxS = max(4, (int)roundf(rx * (1.0f + 0.06f * (1.0f - effLid))));
  int ryS = max(3, (int)roundf(ry * effLid));
  if (ryS <= 4) { drawClosedSlit(ex, ey, rxS, c); return; }
  if ((shape == 1 || shape == 3) && effLid > 0.98f) fCirc(ex, ey, rxS, c);
  else if (shape == 2 && ryS > rxS) {
    fRect(ex - rxS, ey - ryS + rxS, ex + rxS, ey + ryS - rxS, c);
    fCirc(ex, ey - ryS + rxS, rxS, c);
    fCirc(ex, ey + ryS - rxS, rxS, c);
  } else fEll(ex, ey, rxS, ryS, c);
}
static void drawPastelArch(int ex, int ey, float scale) {
  // Exakter froehlicher Bogen wie auf dem Foto (Cyan -> Mint-Creme -> Butter-Gelb)
  int rx = sc(44, scale);
  int ry = sc(38, scale);
  int r = max(4, sc(12, scale));
  int cy = ey + sc(18, scale);
  const int steps = 28;
  for (int i = 0; i <= steps; i++) {
    float t = (float)i / (float)steps;
    float a = 1.08f * PI + t * (0.84f * PI);
    int px = ex + (int)roundf(cosf(a) * rx);
    int py = cy + (int)roundf(sinf(a) * ry);
    fCirc(px, py, r, archGradColor(t));
  }
}
static void drawChickCheeks(int exL, int exR, int ey, float bright) {
  float b = constrain(bright, 0.0f, 1.0f);
  uint16_t outer = gfx->color565(255, (uint8_t)(112 + b * 24), (uint8_t)(124 + b * 28));
  uint16_t inner = gfx->color565(255, (uint8_t)(150 + b * 30), (uint8_t)(160 + b * 28));
  int lx = exL - 22, rx = exR + 22, cy = ey + 58;
  fEll(lx, cy, 34, 17, outer); fEll(lx, cy, 24, 11, inner);
  fEll(rx, cy, 34, 17, outer); fEll(rx, cy, 24, 11, inner);
}
static void drawChickBeak(int bx, int by, float openAmt, float scale) {
  // Zweifarbiger, niedlicher Kueken-Schnabel exakt wie auf dem Foto!
  int hw = sc(36, scale);
  int uh = sc(24, scale);
  int lh = sc(22, scale);
  int gap = (int)roundf(openAmt * sc(12, scale));
  uint16_t topCol   = gfx->color565(255, 212, 76);   // warmes Goldgelb
  uint16_t topHi    = gfx->color565(255, 242, 165);  // weicher Lichtglanz
  uint16_t botCol   = gfx->color565(255, 134, 34);   // sattes Orange
  uint16_t mouthCol = gfx->color565(255, 98, 120);   // suesses Rosa innen

  if (gap > 2) {
    fEll(bx, by + 2, max(6, hw - 10), max(4, gap + 5), mouthCol);
  }
  // Unterer Schnabel (rundes Dreieck nach unten)
  fTri(bx - hw, by + gap, bx + hw, by + gap, bx, by + lh + gap, botCol);
  fCirc(bx, by + lh + gap - 5, max(3, sc(7, scale)), botCol);
  fCirc(bx - hw + 4, by + gap + 1, max(2, sc(5, scale)), botCol);
  fCirc(bx + hw - 4, by + gap + 1, max(2, sc(5, scale)), botCol);
  // Oberer Schnabel (rundes Dreieck nach oben)
  fTri(bx - hw, by - gap, bx + hw, by - gap, bx, by - uh - gap, topCol);
  fCirc(bx, by - uh - gap + 5, max(3, sc(8, scale)), topCol);
  fCirc(bx - hw + 4, by - gap - 1, max(2, sc(5, scale)), topCol);
  fCirc(bx + hw - 4, by - gap - 1, max(2, sc(5, scale)), topCol);
  // Sanfter Glanz oben
  fEll(bx - sc(6, scale), by - gap - sc(9, scale), sc(10, scale), sc(4, scale), topHi);
}
static void drawMusicNote(int x, int y, uint16_t col) {
  fEll(x, y + 18, 9, 6, col);
  fRect(x + 6, y - 6, x + 9, y + 18, col);
  fLine(x + 8, y - 6, x + 19, y - 1, 4, col);
}
static void baseEye(int ex, int ey, uint16_t c, float scale = 1.0f, float lidVal = 1.0f) {
  switch (eyeShape) {
    case 1: drawClassicEye(ex, ey, sc(46, scale), sc(46, scale), 1, c, lidVal); break;
    case 2: drawClassicEye(ex, ey, sc(38, scale), sc(54, scale), 2, c, lidVal); break;
    case 3: drawClassicEye(ex, ey, sc(44, scale), sc(44, scale), 3, c, lidVal); break;
    default: drawClassicEye(ex, ey, sc(EYE_RX, scale), sc(EYE_RY, scale), 0, c, lidVal); break;
  }
}
static void coverTop(int ex, int cutY, int ey, float es = 1.0f) {
  fRect(ex - sc(68, es), ey - sc(90, es), ex + sc(68, es), cutY, COL_BLACK);
}
static void drawEye(int side, int ex, int ey, uint32_t now, float es, float lidVal = 1.0f) {
  uint16_t c = eyeColor();
  if (lidVal <= 0.08f) { drawClosedSlit(ex, ey, sc(46, es), c); return; }
  float ies = es * (0.55f + 0.45f * lidVal);
  switch (cur) {
    case E_NEUTRAL: baseEye(ex, ey, c, es, lidVal); break;
    case E_HAPPY:
    case E_CHIRP:
      drawPastelArch(ex, ey, ies);
      break;
    case E_SQUINT: {
      int a = ex + side * sc(32, ies), tip = ex - side * sc(26, ies);
      fLine(a, ey - sc(32, ies), tip, ey, sc(12, ies), c);
      fLine(tip, ey, a, ey + sc(32, ies), sc(12, ies), c);
      break;
    }
    case E_STAR:
      fStar(ex, ey, (44.0f + 4.0f * sinf(now / 180.0f)) * ies, c);
      fStar(ex, ey, 16.0f * ies, COL_WHITE);
      break;
    case E_SPIRAL: {
      float ph = now * 0.0065f * side;
      for (int i = 0; i < 140; i++) {
        float a = ph + i * 0.17f;
        float r = (2.0f + i * 0.24f) * es;
        fCirc(ex + (int)(cosf(a) * r), ey + (int)(sinf(a) * r), sc(4, es), c);
      }
      break;
    }
    case E_SURPRISED:
      drawClassicEye(ex, ey, sc(48, es), sc(60, es), 0, c, lidVal);
      if (lidVal > 0.40f) fArc(ex, ey - sc(68, es), sc(30, es), sc(12, es), 1.15f * PI, 1.85f * PI, sc(7, es), c);
      break;
    case E_SKEPTIC:
      baseEye(ex, ey, c, es, lidVal);
      if (side == skepSide && lidVal > 0.40f) coverTop(ex, ey - sc(6, es), ey, es);
      break;
    case E_SLEEPY:
      baseEye(ex, ey, c, es, lidVal);
      if (lidVal > 0.40f) coverTop(ex, ey + sc(8, es), ey, es);
      if (side == 1) {
        int zy = ey - sc(50, es) - (int)((now / 45) % 24);
        gfx->setTextSize(3); gfx->setTextColor(c); gfx->setCursor(ex + sc(38, es), zy); gfx->print("z");
        gfx->setTextSize(2); gfx->setCursor(ex + sc(56, es), zy - 16); gfx->print("Z");
      }
      break;
    case E_LOVE:
      fHeart(ex, ey, (40.0f + 5.0f * sinf(now / 150.0f)) * ies, gfx->color565(255, 80, 130));
      break;
    case E_WINK:
      if (side == skepSide) drawPastelArch(ex, ey, ies);
      else baseEye(ex, ey, c, es * 1.04f, lidVal);
      break;
    case E_BLUSH:
      baseEye(ex, ey, c, es * 0.96f, lidVal);
      break;
    case E_CURIOUS:
      if (side == skepSide) {
        baseEye(ex, ey - sc(4, es), c, es * 1.10f, lidVal);
        if (lidVal > 0.40f) fArc(ex, ey - sc(72, es), sc(28, es), sc(10, es), 1.15f * PI, 1.85f * PI, sc(6, es), c);
      } else {
        baseEye(ex, ey + sc(4, es), c, es * 0.84f, lidVal);
      }
      break;
    case E_LAUGH: {
      int bob = (int)(4.0f * sinf(now / 70.0f));
      drawPastelArch(ex, ey + bob, ies);
      break;
    }
    case E_SPARKLE:
      baseEye(ex, ey, c, es * 1.05f, lidVal);
      if (lidVal > 0.35f) {
        int sp = sc(13, es) + (int)(3.5f * sinf(now / 120.0f + side));
        fSparkle4(ex - sc(16, es), ey - sc(18, es), sp, COL_WHITE);
        fSparkle4(ex + sc(18, es), ey + sc(14, es), max(5, sp - sc(4, es)), COL_WHITE);
      }
      break;
    case E_EXHAUSTED: {
      int sigh = (int)(3.0f * sinf(now / 750.0f));
      int eyS = ey + sc(6, es) + sigh;
      baseEye(ex, eyS, c, es * 0.90f, lidVal);
      if (lidVal > 0.40f) {
        int hw = sc(60, es), hh = sc(84, es);
        fRect(ex - hw, eyS - hh, ex + hw, eyS - sc(8, es), COL_BLACK);
        int outer = ex + side * hw, inner = ex - side * hw;
        fTri(inner, eyS - sc(10, es), outer, eyS + sc(10, es), outer, eyS - sc(10, es), COL_BLACK);
        fLine(inner + side * sc(6, es), eyS - sc(4, es), outer - side * sc(4, es), eyS + sc(10, es), sc(6, es), c);
      }
      break;
    }
    default: break;
  }
}
static void drawAccessory(int cx, int ey, uint32_t now) {
  if (accIdx == 0 || !isAccUnlocked(accIdx)) return;
  uint16_t white = gfx->color565(248, 245, 236);
  uint16_t pink = gfx->color565(255, 165, 185);
  uint16_t gold = gfx->color565(255, 210, 65);
  if (accIdx == 1) {  // Eierschale-Haube oben!
    int sy = ey - 84;
    fEll(cx, sy - 6, 66, 36, white);
    fRect(cx - 68, sy - 6, cx + 68, sy + 26, COL_BLACK);
    for (int i = -2; i <= 2; i++) {
      int tx = cx + i * 26;
      fTri(tx - 14, sy - 8, tx + 14, sy - 8, tx, sy + 12, white);
    }
  } else if (accIdx == 2) {  // Hasenohren
    int bob = (int)(3.0f * sinf(now / 360.0f));
    fEll(cx - 42, ey - 110 + bob, 18, 42, white);
    fEll(cx - 42, ey - 108 + bob, 9, 28, pink);
    fEll(cx + 42, ey - 110 - bob, 18, 42, white);
    fEll(cx + 42, ey - 108 - bob, 9, 28, pink);
  } else if (accIdx == 3) {  // Blumenkranz
    uint16_t cols[3] = {gfx->color565(255, 130, 175), gfx->color565(255, 224, 92), gfx->color565(125, 225, 255)};
    for (int i = -1; i <= 1; i++) {
      int fx = cx + i * 44, fy = ey - 88 + abs(i) * 8;
      for (int p = 0; p < 5; p++) {
        float a = p * (2.0f * PI / 5.0f);
        fCirc(fx + (int)(cosf(a) * 10), fy + (int)(sinf(a) * 10), 8, cols[(i + 1) % 3]);
      }
      fCirc(fx, fy, 6, gfx->color565(255, 170, 50));
    }
  } else if (accIdx == 4) {  // Flatternder Schmetterling
    int bx = cx + 82, by = ey - 94 + (int)(6.0f * sinf(now / 260.0f));
    float flap = 0.65f + 0.35f * sinf(now / 85.0f);
    int w = max(6, (int)(16 * flap));
    uint16_t wing = gfx->color565(135, 225, 255);
    fEll(bx - w, by - 4, w, 10, wing);
    fEll(bx + w, by - 4, w, 10, wing);
    fEll(bx - max(4, w - 4), by + 7, max(4, w - 4), 7, gfx->color565(255, 210, 130));
    fEll(bx + max(4, w - 4), by + 7, max(4, w - 4), 7, gfx->color565(255, 210, 130));
    fRect(bx - 2, by - 10, bx + 2, by + 12, gfx->color565(65, 55, 75));
  } else if (accIdx == 5) {  // Gold-Krone
    int by = ey - 86 + (int)(2.5f * sinf(now / 420.0f));
    fRect(cx - 38, by - 12, cx + 38, by, gold);
    fTri(cx - 38, by - 12, cx - 32, by - 40, cx - 12, by - 12, gold);
    fTri(cx - 16, by - 12, cx, by - 48, cx + 16, by - 12, gold);
    fTri(cx + 12, by - 12, cx + 32, by - 40, cx + 38, by - 12, gold);
    fCirc(cx, by - 42, 4, pink);
  }
}

// ---------------------------------------------------- Animation & Blinzeln (50 FPS synchron!)
static void startBlink(uint32_t now) { blinking = true; blinkT0 = now; }
static void showExpr(Expr e, uint32_t now, uint32_t durMs = 3600, int side = 0) {
  nxt = e; swapPending = true;
  if (side == -1 || side == 1) { skepSide = side; keepSide = true; }
  else keepSide = false;
  startBlink(now); exprUntil = now + durMs; joyUntil = 0;
}
static bool blinkable(Expr e) {
  return e == E_NEUTRAL || e == E_SURPRISED || e == E_SKEPTIC || e == E_SLEEPY ||
         e == E_BLUSH || e == E_CURIOUS || e == E_SPARKLE || e == E_EXHAUSTED;
}
static Expr pickExpr() {  // E_SPIRAL nur noch durch Schuetteln!
  static const Expr list[] = {
    E_HAPPY, E_CHIRP, E_WINK, E_LOVE, E_SPARKLE, E_CURIOUS, E_SURPRISED,
    E_BLUSH, E_LAUGH, E_SLEEPY, E_SKEPTIC
  };
  static const uint8_t w[] = {24, 14, 10, 10, 8, 7, 6, 6, 6, 5, 4};  // Summe 100
  int r = random(100), acc = 0;
  for (int i = 0; i < (int)(sizeof(list) / sizeof(list[0])); i++) {
    acc += w[i]; if (r < acc) return list[i];
  }
  return E_HAPPY;
}
static void updateFace(uint32_t now) {
  Expr idleExpr = fotoDefault ? E_HAPPY : E_NEUTRAL;
  static bool wasJoy = false;
  bool joy = !lowBattMode && emotionsOn && (joyUntil != 0) && ((int32_t)(joyUntil - now) > 0);
  if (lowBattMode) {
    joyUntil = 0; wasJoy = false; swapPending = false; cur = nxt = E_EXHAUSTED;
  } else if (!emotionsOn) {
    joyUntil = 0; wasJoy = false;
    if (cur != idleExpr) { cur = nxt = idleExpr; swapPending = false; }
  } else if (joy) {
    cur = E_HAPPY; blinking = false; lid = 1.0f; swapPending = false; exprUntil = joyUntil;
  } else if (wasJoy) {
    joyUntil = 0; nxt = idleExpr; keepSide = false; swapPending = true; startBlink(now);
    exprUntil = now + random(3500, 7500);
  }
  if (emotionsOn) wasJoy = joy;

  if (blinking) {
    uint32_t t = now - blinkT0;
    if (t < BLINK_CLOSE) { float p = t / (float)BLINK_CLOSE; lid = 0.5f * (1.0f + cosf(p * PI)); }
    else if (t < BLINK_CLOSE + BLINK_HOLD) {
      lid = 0.0f;
      if (swapPending) {
        cur = emotionsOn ? nxt : idleExpr;
        if (!keepSide && (cur == E_SKEPTIC || cur == E_WINK || cur == E_CURIOUS)) skepSide = random(2) ? -1 : 1;
        keepSide = false; swapPending = false;
      }
    } else if (t < BLINK_CLOSE + BLINK_HOLD + BLINK_OPEN) {
      float p = (t - BLINK_CLOSE - BLINK_HOLD) / (float)BLINK_OPEN;
      lid = 0.5f * (1.0f - cosf(p * PI));
    } else { blinking = false; lid = 1.0f; }
  } else if (emotionsOn && !lowBattMode && (int32_t)(now - nextBlink) >= 0) {
    if (blinkable(cur)) startBlink(now);
    nextBlink = now + random(2600, 6200);
  }
  if (!lowBattMode && emotionsOn && !touching && (int32_t)(now - exprUntil) >= 0) {
    nxt = (cur == idleExpr) ? pickExpr() : idleExpr;
    swapPending = true; startBlink(now);
    exprUntil = now + ((nxt == idleExpr) ? random(4200, 8800) : random(2600, 4800));
  }
  if ((int32_t)(now - nextGaze) >= 0) {
    if (!lowBattMode && cur != E_SPIRAL && cur != E_EXHAUSTED) {
      tx = random(-24, 25); ty = random(-12, 13);
    } else { tx = 0; ty = 0; }
    nextGaze = now + random(1800, 4200);
  }
  gx += (tx - gx) * 0.10f;
  gy += (ty - gy) * 0.10f;
}

// ---------------------------------------------------- Seiten-Renderer
static void drawEyesPage(uint32_t now) {
  int exL = CX - EYE_DIST + (int)(gx * 0.38f);
  int exR = CX + EYE_DIST + (int)(gx * 0.38f);
  int ey = EYES_Y + (int)(gy * 0.32f);
  float curLid = blinking ? lid : 1.0f;

  // Dauerhafte suesse rosa Baeckchen
  float blushBright = (cur == E_HAPPY || cur == E_CHIRP || cur == E_BLUSH || cur == E_LOVE) ? 1.0f : 0.45f;
  drawChickCheeks(exL, exR, ey, blushBright);

  // Augen
  drawEye(-1, exL, ey, now, 1.0f, curLid);
  drawEye(1, exR, ey, now, 1.0f, curLid);

  // Dauerhafter zweifarbiger Schnabel (bewegt sich bei Piep/Freude!)
  float openAmt = 0.0f;
  if (cur == E_CHIRP) openAmt = 0.45f + 0.55f * fabsf(sinf(now / 120.0f));
  else if (cur == E_HAPPY || cur == E_LAUGH) openAmt = 0.25f + 0.15f * sinf(now / 260.0f);
  else if (cur == E_SURPRISED) openAmt = 0.72f;
  else if (cur == E_LOVE) openAmt = 0.28f;
  drawChickBeak(CX + (int)(gx * 0.42f), BEAK_Y + (int)(gy * 0.28f), openAmt, 1.0f);

  // Piep-Note & Text bei E_CHIRP
  if (cur == E_CHIRP && chirpTextOn) {
    int lift = (int)((now / 40) % 16);
    drawMusicNote(CX + 98, 76 - lift, gfx->color565(255, 224, 92));
    drawCentered(tr("Piep!", "Cheep!"), 2, 62 - lift / 2, gfx->color565(255, 232, 130));
  }

  drawAccessory(CX + (int)(gx * 0.25f), ey, now);

  if (lowBattMode) {
    char bbuf[16];
    snprintf(bbuf, sizeof(bbuf), tr("Akku %d%%", "Batt %d%%"), (int)battPct);
    drawCentered(bbuf, 2, 392, gfx->color565(245, 85, 90));
  }
}

static void drawDailyPage() {
  syncQuestPeriods();
  uint16_t accent = eyeColor();
  uint16_t cardBg = gfx->color565(26, 30, 32);
  uint16_t doneBg = gfx->color565(20, 68, 46);
  uint16_t doneBd = gfx->color565(92, 232, 152);
  drawCentered(tr("FR\303\234HLINGS-QUESTS", "SPRING QUESTS"), 2, 42, accent);
  for (int i = 0; i < 3; i++) {
    int y = 76 + i * 96;
    bool done = isSlotDone(0, (uint8_t)i);
    gfx->fillRoundRect(46, y, 374, 86, 12, done ? doneBg : cardBg);
    gfx->drawRoundRect(46, y, 374, 86, 12, done ? doneBd : accent);
    drawWrappedAt(questText(0, (uint8_t)i), 2, done ? gfx->color565(208, 255, 224) : COL_WHITE, 27, y + 44, 3);
    if (done) fCirc(62, y + 18, 6, doneBd);
  }
  if (!hasValidTime() && dailyDoneCount() == 3) {
    drawBtn(128, 368, 210, 42, cardBg, accent, tr("Neuer Tag >", "New Day >"), 2, COL_WHITE);
  } else {
    char st[40];
    snprintf(st, sizeof(st), tr("Erledigt: %u/3  |  %lu XP", "Done: %u/3  |  %lu XP"), (unsigned)dailyDoneCount(), (unsigned long)qXp);
    drawCentered(st, 2, 376, COL_GREY);
  }
  drawPageDots(1);
}

static void drawSingleQuestPage(uint8_t kind) {
  syncQuestPeriods();
  uint16_t accent = eyeColor();
  uint16_t green = gfx->color565(92, 232, 152);
  bool done = isSlotDone(kind, 0);
  drawCentered(kind == 1 ? tr("WOCHEN-QUEST (+50 XP)", "WEEKLY QUEST (+50 XP)")
                         : tr("MONATS-QUEST (+100 XP)", "MONTHLY QUEST (+100 XP)"), 2, 62, accent);
  gfx->fillRoundRect(46, 122, 374, 158, 16, done ? gfx->color565(20, 68, 46) : gfx->color565(26, 30, 32));
  gfx->drawRoundRect(46, 122, 374, 158, 16, done ? green : accent);
  drawWrappedAt(questText(kind, 0), 2, COL_WHITE, 27, 200, 5);
  if (!done) {
    drawBtn(68, 302, 196, 54, gfx->color565(24, 126, 76), green, tr("ERLEDIGT!", "COMPLETE!"), 2, COL_WHITE);
    drawBtn(274, 302, 124, 54, gfx->color565(30, 34, 38), accent, tr("Tauschen", "Swap"), 2, COL_WHITE);
  } else if (!hasValidTime()) {
    drawBtn(118, 302, 230, 54, gfx->color565(30, 34, 38), accent,
            kind == 1 ? tr("Neue Woche >", "New Week >") : tr("Neuer Monat >", "New Month >"), 2, COL_WHITE);
  } else {
    drawBtn(118, 302, 230, 54, gfx->color565(20, 68, 46), green, tr("GESCHAFFT!", "DONE!"), 2, COL_WHITE);
  }
  drawCentered(tr("Ganz in deinem Tempo!", "Always at your own pace!"), 2, 374, COL_GREY);
  drawPageDots(kind == 1 ? 2 : 3);
}

static void drawAchievPage() {
  uint16_t accent = eyeColor();
  uint16_t gold = gfx->color565(255, 214, 72);
  uint16_t cardBg = gfx->color565(26, 30, 32);
  uint16_t cardBd = gfx->color565(68, 76, 80);
  uint8_t lvl = questLevel();
  char hdr[48];
  snprintf(hdr, sizeof(hdr), "LVL %u  -  %s", (unsigned)lvl, tr(LVL_TITLES_DE[lvl - 1], LVL_TITLES_EN[lvl - 1]));
  drawCentered(hdr, 2, 40, accent);
  int bx = 83, by = 68, bw = 300, bh = 16;
  gfx->fillRoundRect(bx, by, bw, bh, 8, gfx->color565(38, 44, 46));
  float frac = 1.0f;
  if (lvl < LVL_N) {
    uint32_t lo = LVL_XP[lvl - 1], hi = LVL_XP[lvl];
    frac = (hi > lo) ? constrain((float)(qXp - lo) / (float)(hi - lo), 0.0f, 1.0f) : 1.0f;
  }
  int fw = (int)roundf(bw * frac);
  if (fw > 4) gfx->fillRoundRect(bx, by, fw, bh, 8, accent);
  char sub[40];
  snprintf(sub, sizeof(sub), tr("Erfolge: %d/%d  |  %lu XP", "Unlocked: %d/%d  |  %lu XP"), achUnlockedCount(), ACH_N, (unsigned long)qXp);
  drawCentered(sub, 2, 92, COL_GREY);
  int base = achPage * 3;
  for (int i = 0; i < 3; i++) {
    int idx = base + i, y = 122 + i * 70;
    bool got = (qAchBits & (1u << idx)) != 0;
    gfx->fillRoundRect(58, y, 350, 62, 10, got ? gfx->color565(56, 48, 22) : cardBg);
    gfx->drawRoundRect(58, y, 350, 62, 10, got ? gold : cardBd);
    fCirc(84, y + 31, got ? 10 : 7, got ? gold : gfx->color565(80, 88, 90));
    drawTextDE(108, y + 12, tr(ACH_DEFS_DE[idx].title, ACH_DEFS_EN[idx].title), 2, got ? COL_WHITE : COL_GREY);
    drawTextDE(108, y + 36, tr(ACH_DEFS_DE[idx].desc, ACH_DEFS_EN[idx].desc), 1, got ? gfx->color565(250, 232, 175) : gfx->color565(140, 148, 152));
  }
  char pLbl[16]; snprintf(pLbl, sizeof(pLbl), "%d/4 >", (int)achPage + 1);
  drawBtn(68, 342, 104, 48, cardBg, cardBd, pLbl, 2, COL_WHITE);
  drawBtn(178, 342, 114, 48, cardBg, accIdx ? gold : cardBd, tr(ACC_NAMES_DE[accIdx], ACC_NAMES_EN[accIdx]), 1, COL_WHITE);
  drawBtn(298, 342, 100, 48, cardBg, accent, colLabel(), 1, COL_WHITE);
  drawPageDots(4);
}

static void drawQuestConfirmOverlay() {
  uint16_t accent = eyeColor();
  uint16_t green = gfx->color565(92, 232, 152);
  gfx->fillRoundRect(42, 74, 382, 318, 22, gfx->color565(26, 30, 32));
  gfx->drawRoundRect(42, 74, 382, 318, 22, accent);
  const char *hdr = (confirmKind == 0) ? tr("TAGES-QUEST", "DAILY QUEST")
                  : (confirmKind == 1) ? tr("WOCHEN-QUEST", "WEEKLY QUEST")
                                       : tr("MONATS-QUEST", "MONTHLY QUEST");
  drawCentered(hdr, 2, 98, accent);
  drawWrappedAt(questText(confirmKind, confirmSlot), 2, COL_WHITE, 26, 186, 5);
  drawBtn(72, 266, 322, 54, gfx->color565(24, 126, 76), green, tr("ERLEDIGT BEST\303\204TIGEN", "CONFIRM COMPLETE"), 2, COL_WHITE);
  drawBtn(72, 330, 154, 44, gfx->color565(36, 40, 44), accent, tr("Tauschen", "Swap"), 2, COL_WHITE);
  drawBtn(240, 330, 154, 44, gfx->color565(36, 40, 44), COL_GREY, tr("Zur\303\274ck", "Back"), 2, COL_WHITE);
}

static void drawQuestCelebOverlay(uint32_t now) {
  uint16_t accent = eyeColor();
  uint16_t gold = gfx->color565(255, 214, 72);
  float pulse = 1.0f + 0.12f * sinf(now / 130.0f);
  fStar(CX, 134, 40.0f * pulse, gold);
  fStar(CX, 134, 18.0f * pulse, COL_WHITE);
  drawCentered(tr("PIEP! GESCHAFFT!", "CHEEP! COMPLETE!"), 3, 218, COL_WHITE);
  char xpBuf[32]; snprintf(xpBuf, sizeof(xpBuf), "+%u XP", (unsigned)questCelebXp);
  drawCentered(xpBuf, 3, 264, gold);
  if (questCelebNewLvl > questCelebOldLvl && questCelebNote[0]) drawCentered(questCelebNote, 2, 310, accent);
  if (questCelebAch[0]) drawCentered(questCelebAch, 2, 338, gold);
  drawCentered(tr("Tippen zum Weitergehen", "Tap to continue"), 2, 378, COL_GREY);
}

static void drawDayOverlay() {
  uint16_t accent = eyeColor();
  fCirc(CX, CY, 222, gfx->color565(26, 30, 32));
  for (int r = 219; r <= 224; r++) gfx->drawCircle(CX, CY, r, accent);
  fRect(CX - 104, 38, CX + 104, 92, gfx->color565(255, 198, 66));
  struct tm ti;
  if (getLocalTm(ti)) {
    char buf[40];
    snprintf(buf, sizeof(buf), "%s %d", tr(MON_FULL_DE[ti.tm_mon % 12], MON_FULL_EN[ti.tm_mon % 12]), ti.tm_year + 1900);
    drawCentered(buf, 2, 58, COL_BLACK);
    drawCentered(tr(WD_FULL_DE[ti.tm_wday % 7], WD_FULL_EN[ti.tm_wday % 7]), 2, 114, accent);
    snprintf(buf, sizeof(buf), "%02d", ti.tm_mday);
    drawCentered(buf, 7, 152, COL_WHITE);
    snprintf(buf, sizeof(buf), tr("KW %02d  |  %02d:%02d", "WK %02d  |  %02d:%02d"), isoWeekNumber(ti), ti.tm_hour, ti.tm_min);
    drawCentered(buf, 2, 242, COL_GREY);
  } else {
    drawCentered("EASTERBUDDY", 2, 58, COL_BLACK);
    drawChickBeak(CX, 168, 0.25f, 1.5f);
  }
  char sb[40];
  snprintf(sb, sizeof(sb), tr("Level %u  |  %lu XP", "Level %u  |  %lu XP"), (unsigned)questLevel(), (unsigned long)qXp);
  drawCentered(sb, 2, 286, COL_WHITE);
  char qb[40];
  snprintf(qb, sizeof(qb), tr("Quests: %u  |  Piep: %u", "Quests: %u  |  Cheep: %u"),
           (unsigned)(qDoneD + qDoneW + qDoneM), (unsigned)qChirps);
  drawCentered(qb, 2, 318, accent);
  drawCentered(tr("Tippen = Schlie\303\237en", "Tap to close"), 2, 378, COL_GREY);
}

static void drawMiniFlag(int x, int y, int w, int h, bool isEN) {
  if (!isEN) {
    int sh = h / 3;
    gfx->fillRect(x, y, w, sh, COL_BLACK);
    gfx->fillRect(x, y + sh, w, sh, gfx->color565(220, 42, 42));
    gfx->fillRect(x, y + sh * 2, w, h - sh * 2, gfx->color565(255, 204, 0));
  } else {
    gfx->fillRect(x, y, w, h, gfx->color565(18, 48, 128));
    gfx->fillRect(x + w / 2 - 6, y, 12, h, COL_WHITE);
    gfx->fillRect(x, y + h / 2 - 6, w, 12, COL_WHITE);
    gfx->fillRect(x + w / 2 - 3, y, 6, h, gfx->color565(215, 36, 46));
    gfx->fillRect(x, y + h / 2 - 3, w, 6, gfx->color565(215, 36, 46));
  }
  gfx->drawRect(x, y, w, h, COL_WHITE);
}
static void drawLangPicker() {
  uint16_t accent = eyeColor();
  uint16_t cardBg = gfx->color565(26, 30, 32);
  gfx->drawCircle(CX, CY, 224, accent);
  gfx->drawCircle(CX, CY, 221, accent);
  drawCentered("SPRACHE / LANGUAGE", 2, 66, accent);
  drawCentered("Bitte w\303\244hlen / Choose", 2, 98, COL_WHITE);
  gfx->fillRoundRect(68, 148, 330, 84, 16, cardBg);
  gfx->drawRoundRect(68, 148, 330, 84, 16, accent);
  drawMiniFlag(92, 168, 66, 44, false);
  drawTextDE(184, 178, "DEUTSCH", 3, COL_WHITE);
  gfx->fillRoundRect(68, 252, 330, 84, 16, cardBg);
  gfx->drawRoundRect(68, 252, 330, 84, 16, accent);
  drawMiniFlag(92, 272, 66, 44, true);
  drawTextDE(184, 282, "ENGLISH", 3, COL_WHITE);
  drawCentered("Im Men\303\274 \303\244nderbar", 2, 360, COL_GREY);
  drawCentered("Changeable in Menu", 2, 386, COL_GREY);
}
static void drawSettingsPage() {
  uint16_t accent = eyeColor();
  uint16_t cardBg = gfx->color565(26, 30, 32);
  uint16_t cardBd = gfx->color565(68, 76, 80);
  uint16_t greenBd = gfx->color565(92, 232, 152);
  if (setPage == 0) {
    drawCentered("EASTERBUDDY 1/2", 2, 42, accent);
    drawBtn(63, 82, 340, 54, gfx->color565(56, 44, 18), gfx->color565(255, 214, 72), tr("Piep! (Vorschau)", "Cheep! (Demo)"), 2, COL_WHITE);
    const char *onLbl = tr("An", "On"), *offLbl = tr("Aus", "Off");
    drawTwoLineBtn(58, 148, 170, 54, cardBg, emotionsOn ? greenBd : cardBd, tr("EMOTIONEN", "EMOTIONS"), emotionsOn ? onLbl : offLbl);
    drawTwoLineBtn(238, 148, 170, 54, cardBg, chirpTextOn ? greenBd : cardBd, tr("PIEP-TEXT", "CHEEP TEXT"), chirpTextOn ? onLbl : offLbl);
    drawTwoLineBtn(58, 214, 170, 54, cardBg, accent, tr("SPRACHE", "LANGUAGE"), (lang == 1) ? "English" : "Deutsch");
    drawTwoLineBtn(238, 214, 170, 54, cardBg, accent, tr("HELLIGKEIT", "BRIGHTNESS"), tr(BRI_LABELS_DE[briLevel], BRI_LABELS_EN[briLevel]));
    drawBtn(123, 282, 220, 50, cardBg, accent, tr("Aussehen >", "Look >"), 2, COL_WHITE);
    if (battPresent) {
      char bmsg[32];
      snprintf(bmsg, sizeof(bmsg), battCharging ? tr("Akku: %d%% (l\303\244dt)", "Batt: %d%% (chg)") : tr("Akku: %d%%", "Batt: %d%%"), (int)battPct);
      drawCentered(bmsg, 2, 350, lowBattMode ? gfx->color565(245, 70, 75) : accent);
    } else {
      drawCentered(tr("Frohe Ostern! (Offline)", "Happy Easter! (Offline)"), 2, 350, COL_GREY);
    }
    drawCentered(tr("^ Aussehen | v Zur\303\274ck", "^ Look | v Back"), 2, 382, COL_GREY);
  } else {
    drawCentered(tr("AUSSEHEN 2/2", "LOOK 2/2"), 2, 42, accent);
    drawTwoLineBtn(63, 106, 164, 64, cardBg, cardBd, tr("AUGENFORM", "EYE SHAPE"), tr(SHAPE_NAMES_DE[eyeShape], SHAPE_NAMES_EN[eyeShape]));
    gfx->fillRoundRect(239, 106, 164, 64, 10, cardBg);
    gfx->drawRoundRect(239, 106, 164, 64, 10, cardBd);
    const char *cl = tr("FARBE", "COLOR");
    drawTextDE(239 + (164 - textVisualLen(cl) * 6) / 2, 115, cl, 1, gfx->color565(200, 210, 200));
    fCirc(239 + 82, 148, 12, accent);
    gfx->drawCircle(239 + 82, 148, 13, COL_WHITE);
    drawTwoLineBtn(63, 186, 164, 64, cardBg, accIdx ? accent : cardBd, "EXTRA", tr(ACC_NAMES_DE[accIdx], ACC_NAMES_EN[accIdx]));
    drawTwoLineBtn(239, 186, 164, 64, cardBg, fotoDefault ? greenBd : cardBd, tr("FOTO-LOOK", "PHOTO LOOK"), fotoDefault ? tr("An", "On") : tr("Aus", "Off"));
    drawBtn(123, 280, 220, 52, cardBg, accent, tr("< Zur\303\274ck (1/2)", "< Back (1/2)"), 2, COL_WHITE);
    drawCentered(tr("v Seite 1 | ^ Zur\303\274ck", "v Page 1 | ^ Back"), 2, 382, COL_GREY);
  }
}

// ---------------------------------------------------- Touch & BOOT
static void touchToLogical(int &x, int &y) {
  int ox = x, oy = y;
  switch (rotK & 3) {
    case 1: x = oy; y = H - 1 - ox; break;
    case 2: x = W - 1 - ox; y = H - 1 - oy; break;
    case 3: x = W - 1 - oy; y = ox; break;
    default: break;
  }
  x = constrain(x, 0, W - 1); y = constrain(y, 0, H - 1);
}
static void handlePageTap(int x, int y, uint32_t now) {
  if (page == P_DAILY) {
    for (int i = 0; i < 3; i++) {
      if (hitRect(x, y, 46, 76 + i * 96, 374, 86)) {
        if (!isSlotDone(0, (uint8_t)i)) { confirmKind = 0; confirmSlot = (uint8_t)i; questConfirmActive = true; }
        return;
      }
    }
    if (!hasValidTime() && dailyDoneCount() == 3 && hitRect(x, y, 128, 368, 210, 42)) {
      qOffD++; qDailyDoneMask = 0; qSkipD[0] = qSkipD[1] = qSkipD[2] = 0;
      prefs.putUShort("qod", qOffD); prefs.putUChar("qdm", 0);
      prefs.putUChar("qs0", 0); prefs.putUChar("qs1", 0); prefs.putUChar("qs2", 0);
    }
  } else if (page == P_WEEKLY || page == P_MONTHLY) {
    uint8_t kind = (page == P_WEEKLY) ? 1 : 2;
    bool done = isSlotDone(kind, 0);
    if (!done && (hitRect(x, y, 68, 302, 196, 54) || hitRect(x, y, 46, 122, 374, 158))) {
      confirmKind = kind; confirmSlot = 0; questConfirmActive = true;
    } else if (!done && hitRect(x, y, 274, 302, 124, 54)) {
      if (kind == 1) { qSkipW++; prefs.putUChar("qsw", qSkipW); }
      else { qSkipM++; prefs.putUChar("qsm", qSkipM); }
    } else if (done && !hasValidTime() && hitRect(x, y, 118, 302, 230, 54)) {
      if (kind == 1) { qOffW++; qWeeklyDone = 0; qSkipW = 0; prefs.putUShort("qow", qOffW); prefs.putUChar("qwd", 0); prefs.putUChar("qsw", 0); }
      else { qOffM++; qMonthlyDone = 0; qSkipM = 0; prefs.putUShort("qom", qOffM); prefs.putUChar("qmd", 0); prefs.putUChar("qsm", 0); }
    }
  } else if (page == P_ACHIEV) {
    if (hitRect(x, y, 68, 342, 104, 48)) achPage = (uint8_t)((achPage + 1) % 4);
    else if (hitRect(x, y, 178, 342, 114, 48)) { accIdx = nextUnlockedAcc(accIdx); prefs.putUChar("acc", accIdx); }
    else if (hitRect(x, y, 298, 342, 100, 48)) { colIdx = nextUnlockedColor(colIdx); prefs.putUChar("col", colIdx); }
  } else if (page == P_SETTINGS) {
    if (setPage == 0) {
      if (hitRect(x, y, 63, 82, 340, 54)) {
        page = P_EYES; setPage = 0; qChirps++; prefs.putUShort("qch", qChirps); checkNewAchievements();
        showExpr(E_CHIRP, now, 3200);
      } else if (hitRect(x, y, 58, 148, 170, 54)) {
        emotionsOn = !emotionsOn; prefs.putBool("emo", emotionsOn);
        if (!emotionsOn) { cur = nxt = fotoDefault ? E_HAPPY : E_NEUTRAL; joyUntil = 0; swapPending = false; }
      } else if (hitRect(x, y, 238, 148, 170, 54)) { chirpTextOn = !chirpTextOn; prefs.putBool("ct", chirpTextOn); }
      else if (hitRect(x, y, 58, 214, 170, 54)) { lang = (lang == 0) ? 1 : 0; prefs.putUChar("lang", lang); }
      else if (hitRect(x, y, 238, 214, 170, 54)) {
        briLevel = (uint8_t)((briLevel + 1) % 3); prefs.putUChar("bri", briLevel); panel->setBrightness(BRI_VALS[briLevel]);
      } else if (hitRect(x, y, 123, 282, 220, 50)) setPage = 1;
    } else {
      if (hitRect(x, y, 63, 106, 164, 64)) { eyeShape = (uint8_t)((eyeShape + 1) % SHAPE_N); prefs.putUChar("shape", eyeShape); }
      else if (hitRect(x, y, 239, 106, 164, 64)) { colIdx = nextUnlockedColor(colIdx); prefs.putUChar("col", colIdx); }
      else if (hitRect(x, y, 63, 186, 164, 64)) { accIdx = nextUnlockedAcc(accIdx); prefs.putUChar("acc", accIdx); }
      else if (hitRect(x, y, 239, 186, 164, 64)) {
        fotoDefault = !fotoDefault; prefs.putBool("foto", fotoDefault);
        cur = nxt = fotoDefault ? E_HAPPY : E_NEUTRAL; swapPending = false;
      } else if (hitRect(x, y, 123, 280, 220, 52)) setPage = 0;
    }
  } else if (page == P_EYES && emotionsOn && !lowBattMode) {
    qChirps++; prefs.putUShort("qch", qChirps); checkNewAchievements();
    static const Expr react[] = {E_CHIRP, E_HAPPY, E_CHIRP, E_LOVE, E_WINK, E_SPARKLE, E_LAUGH};
    showExpr(react[random(sizeof(react) / sizeof(react[0]))], now, 3200, (x < CX) ? -1 : 1);
  }
}
static void handleTouch(uint32_t now) {
  static uint32_t lastPoll = 0, lastSeen = 0, t0 = 0;
  static uint8_t missCnt = 2;
  static bool down = false;
  static int sx = 0, sy = 0, mx = 0, my = 0, sxL = 0, syL = 0;
  if (now - lastPoll < 25) return;
  lastPoll = now;
  if (touchOk) {
    TouchPoints tp = touch.getTouchPoints();
    if (tp.hasPoints()) {
      const TouchPoint &p = tp.getPoint(0);
      lastSeen = now; missCnt = 0; mx = p.x; my = p.y;
    } else if (missCnt < 2) missCnt++;
  }
  bool pressed = (missCnt < 2);
  if (pressed) {
    int lx = mx, ly = my; touchToLogical(lx, ly); lxLog = lx; lyLog = ly;
    if (!down) { down = true; t0 = now; sx = mx; sy = my; sxL = lx; syL = ly; }
    touching = true;
    if (!dayOverlayActive && !lowBattMode && emotionsOn && page == P_EYES && now - t0 >= 250) joyUntil = now + 2200;
  } else touching = false;

  if (!pressed && down) {
    down = false;
    uint32_t dur = (lastSeen >= t0) ? (lastSeen - t0) : 0;
    int moved = abs(mx - sx) + abs(my - sy);
    int dxl = lxLog - sxL, dyl = lyLog - syL;
    int ax = abs(dxl), ay = abs(dyl);

    if (langSetupActive) {
      if (dur < 550 && ax < 60 && ay < 60) {
        if (hitRect(lxLog, lyLog, 58, 140, 350, 100)) { lang = 0; prefs.putUChar("lang", 0); langSetupActive = false; }
        else if (hitRect(lxLog, lyLog, 58, 244, 350, 100)) { lang = 1; prefs.putUChar("lang", 1); langSetupActive = false; }
      }
      lastGlobalTap = 0; return;
    }
    if ((int32_t)(questCelebUntil - now) > 0) { questCelebUntil = 0; lastGlobalTap = 0; return; }
    if (dayOverlayActive) { if ((now - dayOverlayAt) > 350) dayOverlayActive = false; lastGlobalTap = 0; return; }
    if (questConfirmActive) {
      lastGlobalTap = 0;
      if (ax >= ay && ax > 90 && dur < 800) { questConfirmActive = false; return; }
      if (dur < 450 && moved < 55) {
        if (hitRect(lxLog, lyLog, 72, 266, 322, 54)) { questConfirmActive = false; completeQuest(confirmKind, confirmSlot, now); }
        else if (hitRect(lxLog, lyLog, 72, 330, 154, 44)) {
          if (confirmKind == 0) { qSkipD[confirmSlot]++; prefs.putUChar(confirmSlot == 0 ? "qs0" : (confirmSlot == 1 ? "qs1" : "qs2"), qSkipD[confirmSlot]); }
          else if (confirmKind == 1) { qSkipW++; prefs.putUChar("qsw", qSkipW); }
          else { qSkipM++; prefs.putUChar("qsm", qSkipM); }
          questConfirmActive = false;
        } else if (hitRect(lxLog, lyLog, 240, 330, 154, 44)) questConfirmActive = false;
      }
      return;
    }
    if (ay > ax && ay > 70 && dur < 800) {
      lastGlobalTap = 0;
      if (page == P_SETTINGS) {
        if (dyl < 0) { if (setPage == 0) setPage = 1; else { page = prevMainPage; setPage = 0; } }
        else { if (setPage == 1) setPage = 0; else { page = prevMainPage; setPage = 0; } }
      } else { prevMainPage = page; page = P_SETTINGS; setPage = 0; joyUntil = 0; }
      return;
    }
    if (ax >= ay && ax > 90 && dur < 800) {
      lastGlobalTap = 0;
      if (page == P_SETTINGS) page = prevMainPage;
      else { page = (uint8_t)((page + (dxl < 0 ? 1 : MAIN_PAGE_N - 1)) % MAIN_PAGE_N); prevMainPage = page; }
      setPage = 0; joyUntil = 0; return;
    }
    bool isShortTap = (dur < 450 && moved < 55);
    bool allowDbl = (page == P_EYES || page == P_ACHIEV || page == P_SETTINGS);
    if (allowDbl && isShortTap && lastGlobalTap > 0 && t0 >= lastGlobalTap && (t0 - lastGlobalTap) <= 650 && lastTapPage == page) {
      lastGlobalTap = 0; dayOverlayActive = true; dayOverlayAt = now; joyUntil = 0; return;
    }
    if (allowDbl && isShortTap) { lastGlobalTap = lastSeen; lastTapPage = page; }
    else lastGlobalTap = 0;
    if (isShortTap) handlePageTap(lxLog, lyLog, now);
  }
}
static void handleButton(uint32_t now) {
  static bool down = false;
  static uint32_t t0 = 0;
  bool b = (digitalRead(BOOT_PIN) == LOW);
  if (b && !down) { down = true; t0 = now; }
  if (!b && down) {
    down = false; uint32_t d = now - t0;
    if (langSetupActive && d > 30 && d <= 900) { lang = 0; prefs.putUChar("lang", 0); langSetupActive = false; return; }
    if (d > 3000) { rotK = (rotK + 1) & 3; prefs.putUChar("rot", rotK); delay(100); ESP.restart(); }
    else if (d > 900) { colIdx = nextUnlockedColor(colIdx); prefs.putUChar("col", colIdx); }
    else if (d > 30) { eyeShape = (uint8_t)((eyeShape + 1) % SHAPE_N); prefs.putUChar("shape", eyeShape); }
  }
}

// ---------------------------------------------------- RTC, PMIC (AXP2101) & IMU (QMI8658)
static uint8_t bcd2dec(uint8_t v) { return ((v >> 4) * 10) + (v & 0x0F); }
static bool rtcLoadToSystem() {
  Wire.beginTransmission(RTC_ADDR); Wire.write((uint8_t)0x04);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((uint8_t)RTC_ADDR, (size_t)7) != 7) return false;
  uint8_t b[7]; for (int i = 0; i < 7; i++) b[i] = Wire.read();
  rtcOk = true;
  if (b[0] & 0x80) return false;
  int ss = bcd2dec(b[0] & 0x7F), mm = bcd2dec(b[1] & 0x7F), hh = bcd2dec(b[2] & 0x3F);
  int dd = bcd2dec(b[3] & 0x3F), mo = bcd2dec(b[5] & 0x1F), yy = 2000 + bcd2dec(b[6]);
  if (yy < 2024 || mo < 1 || mo > 12 || dd < 1 || dd > 31 || hh > 23 || mm > 59 || ss > 59) return false;
  int y = yy - (mo <= 2), era = (y >= 0 ? y : y - 399) / 400, yoe = y - era * 400;
  int doy = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + dd - 1;
  int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  time_t ep = (time_t)((int64_t)(era * 146097 + doe - 719468) * 86400LL + hh * 3600LL + mm * 60LL + ss);
  struct timeval tv = {ep, 0}; settimeofday(&tv, nullptr);
  return true;
}
static bool i2cReadReg(uint8_t addr, uint8_t reg, uint8_t &out) {
  Wire.beginTransmission(addr); Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((uint8_t)addr, (size_t)1) != 1) return false;
  out = Wire.read(); return true;
}
static bool i2cWriteReg(uint8_t addr, uint8_t reg, uint8_t val) {
  Wire.beginTransmission(addr); Wire.write(reg); Wire.write(val);
  return (Wire.endTransmission() == 0);
}
static void initPMU() {
  uint8_t id = 0;
  if (i2cReadReg(AXP2101_ADDR, 0x03, id) && id == 0x4A) { i2cWriteReg(AXP2101_ADDR, 0x30, 0x0F); pmuOk = true; }
}
static void pollBattery(uint32_t now) {
  static uint32_t lastBatPoll = 0;
  if (!pmuOk || (lastBatPoll != 0 && (now - lastBatPoll < 3000))) return;
  lastBatPoll = now;
  uint8_t st1 = 0, st2 = 0, pct = 0;
  if (!i2cReadReg(AXP2101_ADDR, 0x00, st1) || !i2cReadReg(AXP2101_ADDR, 0x01, st2)) return;
  if (!i2cReadReg(AXP2101_ADDR, 0xA4, pct)) return;
  battPresent = ((st1 & 0x08) != 0) && pct <= 100;
  battCharging = ((st2 & 0x60) == 0x20);
  if (battPresent) {
    battPct = pct;
    if (pct <= 20) {
      if (lowBattHits < 3) lowBattHits++;
      if (lowBattHits >= 2 && !lowBattMode) { lowBattMode = true; cur = nxt = E_EXHAUSTED; swapPending = false; joyUntil = 0; }
    } else {
      lowBattHits = 0;
      if (lowBattMode && pct >= 23) { lowBattMode = false; cur = nxt = fotoDefault ? E_HAPPY : E_NEUTRAL; swapPending = false; }
    }
  } else { battPct = 100; lowBattHits = 0; lowBattMode = false; }
}
static void initIMU() {
  static const uint8_t ADDRS[2] = {0x6B, 0x6A};
  for (int i = 0; i < 2; i++) {
    imuAddr = ADDRS[i]; uint8_t id = 0;
    if (i2cReadReg(imuAddr, 0x00, id) && id == 0x05) {
      if (i2cWriteReg(imuAddr, 0x02, 0x60) && i2cWriteReg(imuAddr, 0x03, 0x23) && i2cWriteReg(imuAddr, 0x08, 0x01)) {
        imuOk = true; Serial.println("QMI8658 IMU bereit"); return;
      }
    }
  }
  imuOk = false;
}
static void pollShakeImu(uint32_t now) {
  static uint32_t lastPoll = 0, lastPeakAt = 0, windowStart = 0, lastShakeAt = 0;
  static float prevAx = 0.0f, prevAy = 0.0f, prevAz = 1.0f;
  static bool hasPrev = false; static uint8_t peaks = 0;
  if (!imuOk || (now - lastPoll < 30)) return;
  lastPoll = now;
  Wire.beginTransmission(imuAddr); Wire.write((uint8_t)0x35);
  if (Wire.endTransmission(false) != 0) return;
  if (Wire.requestFrom((uint8_t)imuAddr, (size_t)6) != 6) return;
  uint8_t b[6]; for (int i = 0; i < 6; i++) b[i] = Wire.read();
  float ax = (int16_t)((uint16_t)b[0] | ((uint16_t)b[1] << 8)) / 4096.0f;
  float ay = (int16_t)((uint16_t)b[2] | ((uint16_t)b[3] << 8)) / 4096.0f;
  float az = (int16_t)((uint16_t)b[4] | ((uint16_t)b[5] << 8)) / 4096.0f;
  if (!hasPrev) { prevAx = ax; prevAy = ay; prevAz = az; hasPrev = true; return; }
  float jerk = fabsf(ax - prevAx) + fabsf(ay - prevAy) + fabsf(az - prevAz);
  float dev = fabsf(sqrtf(ax * ax + ay * ay + az * az) - 1.0f);
  prevAx = ax; prevAy = ay; prevAz = az;
  if (peaks > 0 && (now - windowStart) > 700) peaks = 0;
  if ((jerk > 1.45f || dev > 1.05f) && (now - lastPeakAt) > 80) {
    lastPeakAt = now; if (peaks == 0) windowStart = now; peaks++;
    if (peaks >= 3 && (lastShakeAt == 0 || (now - lastShakeAt) > 4500)) {
      peaks = 0; lastShakeAt = now;
      if (page == P_EYES && emotionsOn && !lowBattMode && !langSetupActive && !dayOverlayActive) {
        cur = E_SPIRAL; nxt = fotoDefault ? E_HAPPY : E_NEUTRAL; swapPending = false; blinking = false; lid = 1.0f; joyUntil = 0; exprUntil = now + 3800;
      }
    }
  }
}

// ---------------------------------------------------- Setup / Loop
static uint8_t teFailStreak = 0;
static void flushDisplay() {
  if (teFailStreak < 5) {
    uint32_t t0 = micros();
    while (digitalRead(LCD_TE) == HIGH && (uint32_t)(micros() - t0) < 6000u) {}
    t0 = micros();
    bool gotEdge = false;
    while ((uint32_t)(micros() - t0) < 22000u) {
      if (digitalRead(LCD_TE) == HIGH) { gotEdge = true; break; }
    }
    if (gotEdge) teFailStreak = 0;
    else teFailStreak++;
  }
  gfx->flush();
}

void setup() {
  Serial.begin(115200);
  randomSeed((uint32_t)micros() ^ (uint32_t)ESP.getEfuseMac());
  setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1); tzset();
  pinMode(BOOT_PIN, INPUT_PULLUP);
  prefs.begin("easterbuddy", false);
  rotK = prefs.getUChar("rot", 1) & 3;
  uint8_t savedLang = prefs.getUChar("lang", 255);
  if (savedLang > 1) { lang = 0; langSetupActive = true; }
  else { lang = savedLang; langSetupActive = false; }
  loadState();
  colIdx = prefs.getUChar("col", 0);
  if (colIdx >= PAL_N && !isSpecColUnlocked(colIdx)) colIdx = 0;
  accIdx = prefs.getUChar("acc", 0);
  if (!isAccUnlocked(accIdx)) accIdx = 0;
  eyeShape = prefs.getUChar("shape", 0) % SHAPE_N;
  briLevel = (uint8_t)constrain((int)prefs.getUChar("bri", 2), 0, 2);
  emotionsOn = prefs.getBool("emo", true);
  chirpTextOn = prefs.getBool("ct", true);
  fotoDefault = prefs.getBool("foto", false);
  cur = nxt = fotoDefault ? E_HAPPY : E_NEUTRAL;

  gfx = new Arduino_Canvas(W, H, panel, 0, 0, rotK);
  if (!gfx->begin(80000000)) Serial.println("Display-Init fehlgeschlagen");
  panel->setBrightness(BRI_VALS[briLevel]);
  pinMode(LCD_TE, INPUT_PULLDOWN);
  bus->beginWrite();
  bus->writeC8D8(0x35, 0x00);  // CO5300 TEON: V-Blank VSync auf GPIO 13 aktivieren
  bus->endWrite();
  gfx->setTextWrap(false);
  gfx->fillScreen(COL_BLACK);
  gfx->flush();

  Wire.begin(I2C_SDA, I2C_SCL);
  initPMU();
  initIMU();
  rtcLoadToSystem();
  touch.setPins(TP_RST, TP_INT);
  touchOk = touch.begin(Wire, CST92XX_SLAVE_ADDRESS, I2C_SDA, I2C_SCL);
}

void loop() {
  uint32_t now = millis();
  pollBattery(now);
  pollShakeImu(now);
  handleButton(now);
  handleTouch(now);

  if (dayOverlayActive && (now - dayOverlayAt > 30000)) dayOverlayActive = false;

  if (now - lastFrame < 14) return;
  lastFrame = now;
  updateFace(now);
  gfx->fillScreen(COL_BLACK);
  if (langSetupActive) drawLangPicker();
  else if ((int32_t)(questCelebUntil - now) > 0) drawQuestCelebOverlay(now);
  else if (dayOverlayActive) drawDayOverlay();
  else if (questConfirmActive) drawQuestConfirmOverlay();
  else if (page == P_DAILY) drawDailyPage();
  else if (page == P_WEEKLY) drawSingleQuestPage(1);
  else if (page == P_MONTHLY) drawSingleQuestPage(2);
  else if (page == P_ACHIEV) drawAchievPage();
  else if (page == P_SETTINGS) drawSettingsPage();
  else drawEyesPage(now);
  flushDisplay();
}
