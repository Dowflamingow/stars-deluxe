#include "Controller.hpp"

#include <CTRPluginFramework.hpp>
#include <cmath>
#include <cstdlib>

#include "Buttons.hpp"
#include "Scene.hpp"
#include "Where.hpp"
#include "Widescreen.hpp"

namespace OneScreen
{
    using namespace CTRPluginFramework;

    // The field's move models (Where.cpp): manager +0x0C holds 35 model pointers, [0] the player.
    static const u32 GameManagerPtr = 0x6A59C4, GmField = 0x24, FieldMoveModels = 0xCC;
    static const u32 VtMoveModelManager = 0x64C628, ManagerModels = 0x0C, ModelCount = 35;
    static const u32 ModelPos = 0x3B0;

    static const float Pi = 3.14159265f;

    static float WrapAngle(float a)
    {
        while (a > Pi) a -= 2 * Pi;
        while (a <= -Pi) a += 2 * Pi;
        return a;
    }

    // --- the walker -------------------------------------------------------------------------
    struct Point { float x, z; };

    static bool s_active = false;
    static std::vector<Point> s_path;   // remaining waypoints; the last one is the goal
    static float s_tol = 40.0f;         // arrival radius (world units) for the goal
    static u32 s_maxFrames = 3600, s_frames = 0;
    static u16 s_zone = 0;
    static bool s_anyZone = false;      // keep walking across zone changes (outdoor zone edges)
    // Camera: stick angle + offset = world angle of motion (learned from the player's own moves).
    static float s_offset = 0.0f;
    static bool s_offsetKnown = false;
    // Progress watch and obstacle sliding.
    static float s_lastX = 0, s_lastZ = 0, s_checkX = 0, s_checkZ = 0;
    static u32 s_checkFrame = 0;
    static int s_deflect = 0;           // index into the deflection list (0 = straight)
    static u32 s_deflectUntil = 0;
    static float s_lastStickAngle = 0.0f;
    static u32 s_neutralUntil = 0;
    static float s_moved = 0.0f;        // total distance walked
    static float s_blockX = 0.0f, s_blockZ = 0.0f, s_blockTX = 0.0f, s_blockTZ = 0.0f;   // first bump
    static bool s_blocked = false;
    static float s_checkDist = 0.0f;    // distance to the current target at the last check
    static float s_bestDist = 1e9f;     // best distance to the goal so far
    static u32 s_bestFrame = 0;
    static float s_fullSpeed = 0.0f;    // the player's step per frame at full speed (slides are slower)
    static u32 s_calibrateUntil = 0;    // start of a walk: trust the first full-speed measurement
    static float s_candidate = 0.0f;    // a different camera angle seen repeatedly (camera cut)
    static int s_candidateCount = 0;
    static std::string s_result = "idle";

    static const float Deflections[] = { 0.0f, 0.9f, -0.9f, 1.6f, -1.6f, 2.3f, -2.3f };
    static const int DeflectionCount = 7;

    static void Finish(const std::string &why, const WhereState &w, std::vector<std::string> &log)
    {
        s_active = false;
        ButtonsStick(0, 0, 0);
        s_result = why;
        log.push_back(Utils::Format("ctl: goto %s at %.0f %.0f zone %u after %lu frames, walked %.0f, %u waypoints left",
                                    why.c_str(), w.x, w.z, (unsigned)w.zone, (unsigned long)s_frames, s_moved,
                                    (unsigned)s_path.size())
                      + (s_blocked ? Utils::Format(", bumped at %.0f %.0f toward %.0f %.0f", s_blockX, s_blockZ, s_blockTX, s_blockTZ)
                                   : std::string()));
    }

    static void Start(const std::vector<Point> &path, float tol, u32 maxFrames, bool anyZone)
    {
        const WhereState w = ReadWhere();
        s_path = path;
        s_tol = tol;
        s_maxFrames = maxFrames;
        s_anyZone = anyZone;
        s_frames = 0;
        s_moved = 0.0f;
        s_zone = w.zone;
        s_lastX = s_checkX = w.x;
        s_lastZ = s_checkZ = w.z;
        s_checkFrame = 0;
        s_deflect = 0;
        s_deflectUntil = 0;
        s_neutralUntil = 0;
        s_checkDist = 1e9f;
        s_blocked = false;
        s_bestDist = 1e9f;
        s_bestFrame = 0;
        s_candidateCount = 0;
        s_calibrateUntil = 20;
        // Re-learn the walking speed too: indoors the player is slower than the running speed
        // learned outside, and "full speed" gates every camera measurement (with a stale, higher
        // reference a camera carried in from outside was never corrected).
        s_fullSpeed = 0.0f;
        s_active = !path.empty() && w.valid;
        s_result = s_active ? "walking" : "refused (not in the field)";
    }

    void ControllerFrame(u32 sceneManager, std::vector<std::string> &log)
    {
        if (!s_active)
            return;
        s_frames++;
        const WhereState w = ReadWhere();
        if (!w.valid)
        {
            const std::string scene = SceneModule(sceneManager);
            Finish(scene == "Battle" ? "battle" : "scene " + (scene.empty() ? std::string("(none)") : scene), w, log);
            return;
        }
        std::string l1, l2, who;
        if (FieldDialogueLines(l1, l2, who))
        {
            Finish("text", w, log);
            return;
        }
        if (w.zone != s_zone && !s_anyZone)
        {
            Finish("zone", w, log);
            return;
        }
        if (s_frames > s_maxFrames)
        {
            Finish("timeout", w, log);
            return;
        }

        // Learn the camera from the last frames' motion under a known stick angle.
        const float mx = w.x - s_lastX, mz = w.z - s_lastZ;
        const float step = std::sqrt(mx * mx + mz * mz);
        if (step > 1.5f && step < 60.0f && s_frames > 2 && s_neutralUntil < s_frames)
        {
            // World angle: 0 = north (-z), clockwise toward east (+x).
            const float moveAngle = std::atan2(mx, -mz);
            const float measured = WrapAngle(moveAngle - s_lastStickAngle);
            const float err = WrapAngle(measured - s_offset);
            s_fullSpeed = std::max(step, s_fullSpeed * 0.995f);
            const bool full = step >= 0.85f * s_fullSpeed;      // not sliding along a wall
            if (!s_offsetKnown)
                s_offset = measured, s_offsetKnown = true;
            else if (s_frames <= s_calibrateUntil && s_frames >= 4 && full)
                s_offset = measured, s_calibrateUntil = 0;      // fresh walk: the camera may have moved
            else if (std::fabs(err) < 0.5f && full)
                s_offset = WrapAngle(s_offset + 0.25f * err);    // small drift: follow it
            else if (full)
            {
                // Far off at full speed: a camera cut. Adopt it when seen consistently.
                if (s_candidateCount > 0 && std::fabs(WrapAngle(measured - s_candidate)) < 0.3f)
                    s_candidateCount++;
                else
                    s_candidate = measured, s_candidateCount = 1;
                if (s_candidateCount >= 10)
                    s_offset = s_candidate, s_candidateCount = 0;
            }
        }
        if (step < 60.0f)
            s_moved += step;
        s_lastX = w.x;
        s_lastZ = w.z;

        // Waypoints: pass intermediate ones within a wider radius.
        while (!s_path.empty())
        {
            const Point &p = s_path.front();
            const float d = std::hypot(p.x - w.x, p.z - w.z);
            const bool last = s_path.size() == 1;
            if (d > (last ? s_tol : std::max(s_tol, 60.0f)))
                break;
            s_path.erase(s_path.begin());
            s_deflect = 0;
            s_blocked = false;
        }
        if (s_path.empty())
        {
            Finish("arrived", w, log);
            return;
        }
        const Point target = s_path.front();

        // Progress toward the target, every 20 frames: under 6 units closer -> slide (next
        // deflection). No new best distance to the goal for 400 frames -> stuck.
        const Point goal = s_path.back();
        const float goalDist = std::hypot(goal.x - w.x, goal.z - w.z);
        if (goalDist < s_bestDist - 5.0f)
            s_bestDist = goalDist, s_bestFrame = s_frames;
        if (s_frames - s_bestFrame > 400)
        {
            Finish("stuck", w, log);
            return;
        }
        if (s_frames - s_checkFrame >= 20)
        {
            const float dist = std::hypot(target.x - w.x, target.z - w.z);
            const float closer = s_checkDist - dist;
            s_checkDist = dist;
            if (closer < 6.0f)
            {
                if (s_deflect == 0)
                {
                    // The first bump toward this target: where the obstacle is.
                    s_blocked = true;
                    s_blockX = w.x, s_blockZ = w.z, s_blockTX = target.x, s_blockTZ = target.z;
                }
                s_deflect++;
                if (s_deflect >= DeflectionCount)
                {
                    Finish("stuck", w, log);
                    return;
                }
                s_deflectUntil = s_frames + 40;
            }
            else if (s_deflect != 0 && s_frames >= s_deflectUntil)
                s_deflect = 0;  // getting closer again: head straight for the target
            s_checkX = w.x;
            s_checkZ = w.z;
            s_checkFrame = s_frames;
        }

        const float want = std::atan2(target.x - w.x, -(target.z - w.z)) + Deflections[s_deflect];
        const float stickAngle = WrapAngle(want - (s_offsetKnown ? s_offset : 0.0f));
        // Large turns go through a short neutral (an instant reversal of the stick is suspected
        // in three field hangs on 25 Nov).
        if (std::fabs(WrapAngle(stickAngle - s_lastStickAngle)) > 1.6f && s_neutralUntil < s_frames)
        {
            s_neutralUntil = s_frames + 3;
            ButtonsStick(0, 0, 0);
            s_lastStickAngle = stickAngle;
            return;
        }
        if (s_neutralUntil >= s_frames)
            return;
        s_lastStickAngle = stickAngle;
        ButtonsStick((s32)std::lround(150.0f * std::sin(stickAngle)), (s32)std::lround(150.0f * std::cos(stickAngle)), 3);
    }

    // --- commands ---------------------------------------------------------------------------
    static std::string State(u32 sceneManager)
    {
        const std::string scene = SceneModule(sceneManager);
        const WhereState w = ReadWhere();
        std::string l1, l2, who;
        const bool talk = FieldDialogueLines(l1, l2, who);
        std::vector<std::string> labels;
        int cursor = -1;
        const bool choice = FieldChoices(labels, cursor);
        std::string out = Utils::Format("ctl-state: scene %s | zone %u | pos %.1f %.1f %.1f | yaw %d | walk %s",
                                        scene.empty() ? "(none)" : scene.c_str(), (unsigned)(w.valid ? w.zone : 0),
                                        w.x, w.y, w.z, w.yaw, s_result.c_str());
        out += talk ? Utils::Format(" | text \"%s\" \"%s\" \"%s\"", l1.c_str(), l2.c_str(), who.c_str()) : " | text -";
        if (choice)
        {
            out += Utils::Format(" | choice %d", cursor);
            for (const auto &l : labels) out += " [" + l + "]";
        }
        else
            out += " | choice -";
        out += Utils::Format(" | cam %.2f%s", s_offset, s_offsetKnown ? "" : "?");
        return out;
    }

    static std::string Models(void)
    {
        u32 gm = 0, field = 0, manager = 0;
        Process::Read32(GameManagerPtr, gm);
        if (gm) Process::Read32(gm + GmField, field);
        if (field) Process::Read32(field + FieldMoveModels, manager);
        u32 vt = 0;
        if (!manager || !Process::Read32(manager, vt) || vt != VtMoveModelManager)
            return "ctl-models: none";
        std::string out = "ctl-models:";
        for (u32 i = 0; i < ModelCount; i++)
        {
            u32 m = 0, mvt = 0;
            if (!Process::Read32(manager + ManagerModels + i * 4, m) || m == 0 || !Process::Read32(m, mvt))
                continue;
            float x = 0, y = 0, z = 0;
            Process::ReadFloat(m + ModelPos, x);
            Process::ReadFloat(m + ModelPos + 4, y);
            Process::ReadFloat(m + ModelPos + 8, z);
            // +0x2C looks like the object's kind (25 Nov, school grounds: 1 player, 11 trainers,
            // 13 other people, 0 invisible event objects); +0x6C a per-object id; +0x314 -1 when
            // there is no visible model.
            u32 kind = 0, id = 0, shape = 0;
            Process::Read32(m + 0x2C, kind);
            Process::Read32(m + 0x6C, id);
            Process::Read32(m + 0x314, shape);
            out += Utils::Format(" | %lu %08lX vt %06lX pos %.0f %.0f %.0f kind %lu id %lu shape %ld", (unsigned long)i,
                                 (unsigned long)m, (unsigned long)mvt, x, y, z, (unsigned long)kind,
                                 (unsigned long)id, (long)(s32)shape);
        }
        return out;
    }

    bool ControllerCommand(const std::string &args, u32 sceneManager, std::vector<std::string> &log)
    {
        if (args == "state")
            log.push_back(State(sceneManager));
        else if (args == "models")
            log.push_back(Models());
        else if (args == "stop")
        {
            const WhereState w = ReadWhere();
            if (s_active) Finish("stopped", w, log);
            else log.push_back("ctl: not walking");
        }
        else if (args.compare(0, 5, "goto ") == 0 || args.compare(0, 5, "path ") == 0)
        {
            // goto X Z [TOL [FRAMES [any]]] | path X Z X Z ... [tol T] [frames F] [any]
            std::vector<float> nums;
            float tol = 40.0f;
            u32 frames = 3600;
            bool any = false;
            size_t i = 5;
            std::vector<std::string> words;
            while (i < args.size())
            {
                size_t j = args.find(' ', i);
                if (j == std::string::npos) j = args.size();
                if (j > i) words.push_back(args.substr(i, j - i));
                i = j + 1;
            }
            for (size_t k = 0; k < words.size(); k++)
            {
                if (words[k] == "any") any = true;
                else if (words[k] == "tol" && k + 1 < words.size()) tol = (float)std::atof(words[++k].c_str());
                else if (words[k] == "frames" && k + 1 < words.size()) frames = (u32)std::atoi(words[++k].c_str());
                else nums.push_back((float)std::atof(words[k].c_str()));
            }
            std::vector<Point> path;
            if (args[0] == 'g')
            {
                if (nums.size() >= 3) tol = nums[2];
                if (nums.size() >= 4) frames = (u32)nums[3];
                if (nums.size() >= 2) path.push_back({ nums[0], nums[1] });
            }
            else
                for (size_t k = 0; k + 1 < nums.size(); k += 2)
                    path.push_back({ nums[k], nums[k + 1] });
            Start(path, tol, frames, any);
            log.push_back("ctl: " + s_result + Utils::Format(" (%u waypoints, tol %.0f)", (unsigned)path.size(), tol));
        }
        else
            return false;
        return true;
    }
}
