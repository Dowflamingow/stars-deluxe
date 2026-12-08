#pragma once

// Which Pokédex (Zukan) scenes come after a catch, from the order scenes change in. A catch ends
// in the Pokédex with its questions (nickname? and, with a full party, where to send it). Most
// catches go Battle -> Pokédex. But when the battle's experience made one of your Pokémon evolve,
// the evolution runs first: Battle -> Evolution (-> Pokédex, the evolved form's page, ->
// Evolution...) -> Pokédex with the catch's questions. Those were missed, so the questions and
// the "Caught!" card stayed off and the party / Box question showed nowhere (HXW, beta.9).
// After an evolution the Pokédex only counts once a question shows (BattleScreen.cpp): the
// evolution's own Pokédex page asks nothing. Used by BattleScreen; no CTRPF dependency, so
// tests/ can build it on the PC.

#include <string>

namespace OneScreen
{
    struct CatchScenes
    {
        // The Pokédex straight after the battle, or back from a summary on the way.
        bool afterCatch = false;
        // The Pokédex after an evolution that followed the battle: after a catch if it asks.
        bool afterEvolution = false;

        // Call with each scene read; an empty name (a transition) changes nothing.
        void Enter(const std::string &scene)
        {
            if (scene.empty() || scene == m_last)
                return;
            const bool dex = scene == "Zukan";
            const bool wasTrip = m_trip;
            // "See X's summary" / "Check summary of your party" leave the Pokédex for the summary
            // and come back to the same questions: still after the catch (tester, alpha.9). Only
            // the catch's questions offer that, so coming back counts as after the catch.
            const bool away = !dex && scene != "FieldRo" && scene != "Battle" && scene != "Evolution";
            m_trip = away && (m_trip || (m_last == "Zukan" && (afterCatch || afterEvolution)));
            // Battle -> Evolution, and on through more evolutions and their Pokédex pages.
            m_evolved = (scene == "Evolution" && (m_last == "Battle" || m_evolved)) || (dex && m_evolved);
            afterCatch = dex && (m_last == "Battle" || wasTrip);
            afterEvolution = dex && !afterCatch && m_evolved;
            m_last = scene;
        }

    private:
        std::string m_last;
        bool m_trip = false;
        bool m_evolved = false;
    };
}
