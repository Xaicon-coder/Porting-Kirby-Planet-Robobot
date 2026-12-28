// PlanetPort's achievements, in our own words. planetport/obiettivi/recomp-achievements.json is made from this list
// (PlanetPort --achievements): planetport/prova_obiettivi.py checks that they agree.
#include "goals.h"

namespace goals {
const std::vector<Goal> kGoals = {
    // the story
    {1, "area1_clear", "Pianure liberate", "Plains Set Free", "Finisci l'area 1 della storia.", "Clear Area 1 of the story.", 5, PROGRESS, "leaf:green"},
    {2, "area2_clear", "Semaforo verde", "Green Light", "Finisci l'area 2 della storia.", "Clear Area 2 of the story.", 5, PROGRESS, "car:red"},
    {3, "area3_clear", "Alta marea", "High Tide", "Finisci l'area 3 della storia.", "Clear Area 3 of the story.", 10, PROGRESS, "fish:blue"},
    {4, "area4_clear", "Sabbia negli ingranaggi", "Sand in the Gears", "Finisci l'area 4 della storia.", "Clear Area 4 of the story.", 10, PROGRESS, "sun:orange"},
    {5, "area5_clear", "Ultimo giro di pista", "Last Dance", "Finisci l'area 5 della storia.", "Clear Area 5 of the story.", 10, PROGRESS, "music:pink"},
    {6, "story_clear", "Il pianeta è salvo", "Planet Saved", "Finisci la storia.", "Finish the story.", 50, WIN, "trophy:gold"},
};
}  // namespace goals
