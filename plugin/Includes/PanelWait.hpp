#pragma once

// Holds the bottom-screen panel back so it doesn't flash on between two screens. Used by
// AutoPanel; no CTRPF dependency, so tests/ can build it on the PC.

namespace OneScreen
{
    struct PanelWait
    {
        // An HD screen takes a few frames to see its data and hold the panel off (the X menu
        // when X is pressed, the Bag).
        static const int Delay = 15;
        // The Bag's scene stays up about 97 frames after the HD Bag closes; this leaves room.
        static const int ClosedMax = 180;

        int wanted = 0; // frames the panel has been wanted but not shown
        int closed = 0; // frames left after an HD screen closed before its scene ended

        void Reset(void) { wanted = closed = 0; }
        void Closed(void) { closed = ClosedMax; }

        // Call on every frame the panel is off but wanted; true: show it now. `atOnce`: a page
        // whose bottom screen is its content (the Pokédex habitat map, the summary's game page).
        bool Show(bool sceneUp, bool atOnce)
        {
            if (atOnce)
                return true;
            if (closed > 0)
            {
                closed--;
                return false;
            }
            return sceneUp && ++wanted >= Delay;
        }
    };
}
