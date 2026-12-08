// Host tests for CatchScenes (Includes/CatchScenes.hpp): which Pokédex scenes follow a catch.
// Build and run: make -C tests.

#include "CatchScenes.hpp"

#include <cstdio>
#include <initializer_list>

using namespace OneScreen;

static int s_failures = 0;

#define CHECK(cond) \
    do { if (!(cond)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); s_failures++; } } while (0)

static CatchScenes Run(std::initializer_list<const char *> scenes)
{
    CatchScenes c;
    for (const char *s : scenes)
        c.Enter(s);
    return c;
}

int main(void)
{
    // A plain catch: Battle -> Pokédex.
    CatchScenes c = Run({ "FieldRo", "Battle", "Zukan" });
    CHECK(c.afterCatch && !c.afterEvolution);
    // Transitions (no scene) change nothing.
    c.Enter("");
    CHECK(c.afterCatch);
    // Back in the field: over.
    c.Enter("FieldRo");
    CHECK(!c.afterCatch && !c.afterEvolution);

    // A battle without a catch.
    c = Run({ "FieldRo", "Battle", "FieldRo" });
    CHECK(!c.afterCatch && !c.afterEvolution);

    // The bug: one of your Pokémon evolved after the catch's battle. The evolution runs first,
    // then the Pokédex with the catch's questions.
    c = Run({ "FieldRo", "Battle", "", "Evolution", "", "Zukan" });
    CHECK(!c.afterCatch && c.afterEvolution);
    // The evolved form's own Pokédex page, then a second evolution, then the catch's page.
    c = Run({ "Battle", "Evolution", "Zukan", "Evolution", "Zukan" });
    CHECK(c.afterEvolution);
    c.Enter("FieldRo");
    CHECK(!c.afterCatch && !c.afterEvolution);

    // An evolution after a battle with no catch: back to the field, then the player opens the
    // Pokédex from the X menu. Not after a catch.
    c = Run({ "Battle", "Evolution", "FieldRo", "Zukan" });
    CHECK(!c.afterCatch && !c.afterEvolution);
    // An evolution outside battle (Rare Candy, stone): its Pokédex page isn't after a catch.
    c = Run({ "FieldRo", "Evolution", "Zukan" });
    CHECK(!c.afterCatch && !c.afterEvolution);
    // The Pokédex opened from the field.
    c = Run({ "FieldRo", "Zukan" });
    CHECK(!c.afterCatch && !c.afterEvolution);

    // "See its summary" and back: still the catch's questions, with or without an evolution.
    c = Run({ "Battle", "Zukan", "Status", "Zukan" });
    CHECK(c.afterCatch);
    c = Run({ "Battle", "Evolution", "Zukan", "Status", "Zukan" });
    CHECK(c.afterCatch || c.afterEvolution);
    c = Run({ "Battle", "Zukan", "Status", "main:00647FCC", "Zukan" });   // through another app
    CHECK(c.afterCatch);
    // A summary from the field is no trip.
    c = Run({ "FieldRo", "Status", "Zukan" });
    CHECK(!c.afterCatch && !c.afterEvolution);

    if (s_failures != 0)
    {
        std::printf("catch_scenes_test: %d failure(s)\n", s_failures);
        return 1;
    }
    std::printf("catch_scenes_test: all passed\n");
    return 0;
}
// MSVC equivalent (Developer Command Prompt, from tests/):
// cl /nologo /std:c++17 /EHsc /W4 /WX /I ../Includes catch_scenes_test.cpp /Fe:build/catch_scenes_test.exe /Fo:build/
