// PlanetPort's achievements, in our own words. planetport/obiettivi/recomp-achievements.json is made from this list
// (PlanetPort --achievements): planetport/prova_obiettivi.py checks that they agree.
#include "goals.h"

namespace goals {
const std::vector<Goal> kGoals = {
    // the story
    {1, "area1_clear", "Pianure liberate", "Plains Set Free", "Batti il boss dell'area 1.", "Beat the boss of Area 1.", 5, PROGRESS, "leaf:green"},
    {2, "area2_clear", "Semaforo verde", "Green Light", "Batti il boss dell'area 2.", "Beat the boss of Area 2.", 5, PROGRESS, "car:red"},
    {3, "area3_clear", "Alta marea", "High Tide", "Batti il boss dell'area 3.", "Beat the boss of Area 3.", 10, PROGRESS, "fish:blue"},
    {4, "area4_clear", "Sabbia negli ingranaggi", "Sand in the Gears", "Batti il boss dell'area 4.", "Beat the boss of Area 4.", 10, PROGRESS, "sun:orange"},
    {5, "area5_clear", "Fuori tempo", "Off the Beat", "Batti il boss dell'area 5.", "Beat the boss of Area 5.", 10, PROGRESS, "music:pink"},
    {6, "area6_clear", "A bordo", "All Aboard", "Batti il boss dell'area 6.", "Beat the boss of Area 6.", 25, PROGRESS, "key:purple"},
    {7, "story_clear", "Il pianeta è salvo", "Planet Saved", "Finisci la storia.", "Finish the story.", 50, WIN, "trophy:gold"},
    // everything in it
    {8, "cubes_10", "Primi dieci", "First Ten", "Raccogli 10 Code Cube.", "Collect 10 Code Cubes.", 5, EXTRA, "puzzle:cyan"},
    {9, "cubes_50", "Metà del codice", "Half the Code", "Raccogli 50 Code Cube.", "Collect 50 Code Cubes.", 10, EXTRA, "puzzle:blue"},
    {10, "cubes_100", "Codice completo", "Full Code", "Raccogli tutti i 100 Code Cube.", "Collect all 100 Code Cubes.", 50, EXTRA, "puzzle:gold"},
    {11, "ex_first", "Strada nascosta", "Hidden Road", "Finisci un livello EX.", "Clear an EX stage.", 10, EXTRA, "secret:purple"},
    {12, "ex_all", "Nessuna porta chiusa", "No Door Left Locked", "Finisci tutti i livelli EX.", "Clear every EX stage.", 25, EXTRA, "unlock:gold"},
    {13, "stickers_50", "Album iniziato", "Album Started", "Trova 50 adesivi diversi.", "Find 50 different stickers.", 10, EXTRA, "star:pink"},
    {14, "stickers_100", "Album a metà", "Album Half Full", "Trova 100 adesivi diversi.", "Find 100 different stickers.", 25, EXTRA, "star:orange"},
    {15, "stickers_all", "Album completo", "Album Complete", "Trova tutti i 200 adesivi.", "Find all 200 stickers.", 50, EXTRA, "book:gold"},
    // the other modes
    {18, "rumble_hard", "Tutto in ordine", "All Tidied Up", "Finisci Kirby 3D Rumble a difficoltà massima.", "Clear Kirby 3D Rumble on its hardest course.", 10, EXTRA, "target:cyan"},
    {19, "clash_all", "Quattro contro tutti", "Four Against All", "Finisci tutte le missioni di Team Kirby Clash.", "Clear every quest of Team Kirby Clash.", 25, EXTRA, "swords:red"},
    {20, "meta_knight_clear", "Dietro la maschera", "Behind the Mask", "Finisci Meta Knightmare Returns.", "Finish Meta Knightmare Returns.", 25, EXTRA, "sword:blue"},
    {21, "arena_clear", "Ultimo in piedi", "Last One Standing", "Vinci l'Arena.", "Win The Arena.", 25, EXTRA, "medal:orange"},
    {22, "true_arena_clear", "Campione vero", "True Champion", "Vinci la Vera Arena.", "Win The True Arena.", 50, EXTRA, "crown:gold"},
    {23, "complete", "Cento per cento", "One Hundred Percent", "Porta un file al 100%.", "Bring a save file to 100%.", 50, EXTRA, "gem:cyan"},
    // the hard story, which is PlanetPort's own: a second playthrough, so not needed for "Mastered"
    {16, "hard_area1_clear", "Pelle dura", "Thick Skin", "Batti il boss dell'area 1 nella storia difficile.", "Beat the boss of Area 1 in the hard story.", 10, BONUS, "flame:orange"},
    {17, "hard_story_clear", "Senza sconti", "No Mercy", "Finisci la storia difficile.", "Finish the hard story.", 50, BONUS, "flame:red"},
};
}  // namespace goals
