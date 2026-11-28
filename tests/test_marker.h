// ViolinMIDI - tests for the colour marker on the scroll (2.1, app/CameraMarker.h):
// HSV, the pipette on synthetic frames (and its warnings), and the finder in
// camera frames, with brightness and hue changes, two stickers and reflections.
//
// Included by test_main.cpp inside its anonymous namespace (it uses check());
// CameraMarker.h is included at its top.
#pragma once

//==============================================================================
// Synthetic frames: a dim stage, a blue-grey shirt, a face, and round stickers, with noise.
struct MkDisc
{
    double x = 0.0, y = 0.0, r = 0.0;   ///< centre and radius in pixels of the frame (buffer coordinates)
    int red = 0, green = 0, blue = 0;
};

struct MkFrame
{
    std::vector<uint8_t> data;
    cam::PixelView view;
};

/** The colour under other light: its hue turned, its brightness scaled. */
inline void mkLight (int r, int g, int b, float brightness, float hueShift, int& outR, int& outG, int& outB)
{
    const cam::Hsv c = cam::toHsv (r, g, b);
    const float h = std::fmod (c.h + hueShift + 360.0f, 360.0f) / 60.0f;
    const float v = c.v * brightness, s = c.s;
    const int i = (int) std::floor (h);
    const float f = h - (float) i, p = v * (1.0f - s), q = v * (1.0f - s * f), t = v * (1.0f - s * (1.0f - f));
    float rr = v, gg = t, bb = p;
    switch (i % 6)
    {
        case 0: rr = v; gg = t; bb = p; break;
        case 1: rr = q; gg = v; bb = p; break;
        case 2: rr = p; gg = v; bb = t; break;
        case 3: rr = p; gg = q; bb = v; break;
        case 4: rr = t; gg = p; bb = v; break;
        default: rr = v; gg = p; bb = q; break;
    }
    outR = (int) std::lround (rr * 255.0f);
    outG = (int) std::lround (gg * 255.0f);
    outB = (int) std::lround (bb * 255.0f);
}

/** `discs` in buffer pixels; `brightness` and `hueShift` change the stickers only (stage light on them). */
inline MkFrame mkFrame (int w, int h, bool bgra, const std::vector<MkDisc>& discs, unsigned seed,
                        float brightness = 1.0f, float hueShift = 0.0f, float noise = 6.0f, bool plainGrey = false)
{
    MkFrame f;
    const int bytes = bgra ? 4 : 3;
    f.data.assign ((size_t) w * (size_t) h * (size_t) bytes, 0);
    std::mt19937 rng (seed);
    std::normal_distribution<float> n (0.0f, noise);

    std::vector<MkDisc> lit = discs;
    for (MkDisc& d : lit)
        mkLight (d.red, d.green, d.blue, brightness, hueShift, d.red, d.green, d.blue);

    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
        {
            float r = 40, g = 42, b = 48;                                                          // dim stage
            if (plainGrey)
                r = g = b = 120;
            else if (std::hypot (x - w * 0.5, y - h * 0.3) < h * 0.12) { r = 190; g = 140; b = 120; }   // face
            else if (y > h * 0.55) { r = 70; g = 80; b = 110; }                                  // shirt
            for (const MkDisc& d : lit)
                if (std::hypot (x - d.x, y - d.y) <= d.r) { r = (float) d.red; g = (float) d.green; b = (float) d.blue; }

            uint8_t* p = &f.data[((size_t) y * (size_t) w + (size_t) x) * (size_t) bytes];
            const auto put = [&n, &rng] (float v) { return (uint8_t) std::min (255.0f, std::max (0.0f, v + n (rng))); };
            const uint8_t R = put (r), G = put (g), B = put (b);
            if (bgra) { p[0] = B; p[1] = G; p[2] = R; p[3] = 255; }
            else      { p[0] = R; p[1] = G; p[2] = B; }
        }

    f.view.data = f.data.data();
    f.view.width = w;
    f.view.height = h;
    f.view.pixelBytes = bytes;
    f.view.rowBytes = w * bytes;
    f.view.red = bgra ? 2 : 0;
    f.view.green = 1;
    f.view.blue = bgra ? 0 : 2;
    f.view.mirrored = false;
    return f;
}

//==============================================================================
void cameraMarker()
{
    check (! cam::MarkerColour().valid, "no colour before the pipette");

    // --- HSV
    {
        const auto near = [] (const cam::Hsv& c, float h, float s, float v) {
            return std::abs (c.h - h) < 0.5f && std::abs (c.s - s) < 0.005f && std::abs (c.v - v) < 0.005f;
        };
        check (near (cam::toHsv (255, 0, 0), 0.0f, 1.0f, 1.0f), "red is 0 degrees");
        check (near (cam::toHsv (0, 255, 0), 120.0f, 1.0f, 1.0f), "green is 120 degrees");
        check (near (cam::toHsv (0, 0, 255), 240.0f, 1.0f, 1.0f), "blue is 240 degrees");
        const cam::Hsv grey = cam::toHsv (128, 128, 128);
        check (grey.s == 0.0f && std::abs (grey.v - 128.0f / 255.0f) < 1e-5f, "grey has no saturation");
        const cam::Hsv pink = cam::toHsv (255, 0, 128);
        check (std::abs (pink.h - 330.0f) <= 0.5f, "(255, 0, 128) is 330 degrees, found %.2f", (double) pink.h);
        check (cam::toHsv (0, 0, 0).v == 0.0f && cam::toHsv (0, 0, 0).s == 0.0f, "black");
    }

    // --- the colour test: circular hue, scaled tolerances, lower bounds on saturation and value
    {
        cam::MarkerColour c;
        c.valid = true;
        c.hue = 5.0f; c.sat = 0.8f; c.val = 0.8f;
        check (c.matches ({ 355.0f, 0.8f, 0.8f }) && c.matches ({ 18.0f, 0.8f, 0.8f }) && ! c.matches ({ 20.0f, 0.8f, 0.8f }),
               "hue distance is circular, 14 degrees either side");
        check (c.matches ({ 30.0f, 0.8f, 0.8f }, 2.0f) && ! c.matches ({ 30.0f, 0.8f, 0.8f }, 1.0f), "tolerance scale 2 doubles the hue range");
        cam::MarkerColour pale = c;
        pale.sat = 0.4f;   // 0.4 - 0.25 = 0.15, but never below kMinSat 0.3
        check (! pale.matches ({ 5.0f, 0.2f, 0.8f }) && pale.matches ({ 5.0f, 0.31f, 0.8f }), "saturation never below %.2f", (double) cam::MarkerColour::kMinSat);
        cam::MarkerColour dim = c;
        dim.val = 0.3f;
        check (! dim.matches ({ 5.0f, 0.8f, 0.1f }) && dim.matches ({ 5.0f, 0.8f, 0.2f }), "value never below %.2f", (double) cam::MarkerColour::kMinVal);
    }

    // --- the pipette on the preview (320 x 240 RGB)
    const MkDisc green { 160.0, 100.0, 3.9, 80, 235, 90 };   // about 7 x 7 px of neon green (45 px)
    const float trueHue = cam::toHsv (80, 235, 90).h;
    {
        const MkFrame f = mkFrame (320, 240, false, { green }, 1);
        const cam::Pick p = cam::pickColour (f.view, 160.5f / 320.0f, 100.5f / 240.0f);
        check (p.problem == cam::Pick::Problem::none && p.colour.valid, "pick on the sticker: usable colour (problem %d)", (int) p.problem);
        check (std::abs (p.colour.hue - trueHue) <= 3.0f, "picked hue %.1f, truth %.1f", (double) p.colour.hue, (double) trueHue);
        check (p.colour.hueTol >= 8.0f && p.colour.hueTol <= 30.0f && p.colour.satTol >= 0.15f && p.colour.satTol <= 0.45f
                   && p.colour.valTol >= 0.40f && p.colour.valTol <= 0.60f,
               "tolerances inside their clamps: %.1f %.2f %.2f", (double) p.colour.hueTol, (double) p.colour.satTol, (double) p.colour.valTol);
        check (p.pixels >= 40 && p.pixels <= 60, "the sticker is %d px (expected 40 .. 60)", p.pixels);
        check (std::abs (p.colour.area - (float) p.pixels / (320.0f * 240.0f)) < 1e-7f && p.elsewhere < 0.003f, "area and elsewhere");

        const cam::Pick beside = cam::pickColour (f.view, 163.5f / 320.0f, 100.5f / 240.0f);
        check (beside.problem == cam::Pick::Problem::none && std::abs (beside.colour.hue - trueHue) <= 3.0f,
               "a click 3 px beside still finds the sticker (problem %d)", (int) beside.problem);

        cam::PixelView mirrored = f.view;   // the camera buffer: picture x = 1 - buffer x
        mirrored.mirrored = true;
        const cam::Pick m = cam::pickColour (mirrored, 1.0f - 160.5f / 320.0f, 100.5f / 240.0f);
        check (m.problem == cam::Pick::Problem::none && m.pixels == p.pixels, "mirrored view: the click maps to the same sticker");

        const cam::Pick bg = cam::pickColour (f.view, 40.0f / 320.0f, 40.0f / 240.0f);
        check (bg.problem == cam::Pick::Problem::nothing && ! bg.colour.valid, "a click on the dark background: nothing (%d)", (int) bg.problem);
    }
    {
        const MkFrame grey = mkFrame (320, 240, false, {}, 2, 1.0f, 0.0f, 6.0f, true);
        int nothing = 0;
        for (int i = 0; i < 20; ++i)
            nothing += cam::pickColour (grey.view, 0.1f + 0.04f * (float) i, 0.5f).problem == cam::Pick::Problem::nothing ? 1 : 0;
        check (nothing == 20, "clicks on a noisy grey background: nothing (%d of 20)", nothing);

        const MkFrame pale = mkFrame (320, 240, false, { { 160.0, 120.0, 12.0, 230, 184, 200 } }, 3);   // pink, s 0.2
        const cam::Pick pp = cam::pickColour (pale.view, 0.5f, 0.5f);
        check (pp.problem == cam::Pick::Problem::pale && ! pp.colour.valid, "a pale pink area: too pale (%d, s %.2f)", (int) pp.problem, (double) pp.colour.sat);

        const MkFrame dark = mkFrame (320, 240, false, { { 160.0, 120.0, 12.0, 8, 30, 12 } }, 4);      // dark green, v 0.12
        const cam::Pick pd = cam::pickColour (dark.view, 0.5f, 0.5f);
        check (pd.problem == cam::Pick::Problem::dark && ! pd.colour.valid, "a dark green area: too dark (%d, v %.2f)", (int) pd.problem, (double) pd.colour.val);
    }
    {
        // a second green area of 40 x 40 elsewhere: usable, with the warning
        std::vector<MkDisc> discs { green };
        for (int y = 0; y < 40; y += 4)
            for (int x = 0; x < 40; x += 4)
                discs.push_back ({ 250.0 + x, 170.0 + y, 3.0, 80, 235, 90 });
        const MkFrame f = mkFrame (320, 240, false, discs, 5);
        const cam::Pick p = cam::pickColour (f.view, 160.5f / 320.0f, 100.5f / 240.0f);
        check (p.problem == cam::Pick::Problem::common && p.colour.valid && p.elsewhere > 0.003f,
               "the same colour elsewhere: usable with a warning (problem %d, elsewhere %.4f)", (int) p.problem, (double) p.elsewhere);
    }

    // --- the finder in the camera's frames (640 x 480 BGRA, step 2, mirrored)
    const MkDisc sticker { 412.0, 160.0, 7.0, 80, 235, 90 };
    const cam::Hsv stickerHsv = cam::toHsv (80, 235, 90);
    cam::MarkerColour colour;   // as the pipette would set it, with the default tolerances
    colour.valid = true;
    colour.hue = stickerHsv.h;
    colour.sat = stickerHsv.s;
    colour.val = stickerHsv.v;
    colour.area = (float) (3.14159 * 7.0 * 7.0 / (640.0 * 480.0));

    const auto camera = [] (const std::vector<MkDisc>& discs, unsigned seed, float brightness = 1.0f, float hueShift = 0.0f)
    {
        MkFrame f = mkFrame (640, 480, true, discs, seed, brightness, hueShift);
        f.view.mirrored = true;
        return f;
    };
    const float truthX = 1.0f - 412.5f / 640.0f, truthY = 160.5f / 480.0f;

    {
        cam::MarkerFinder finder;
        finder.prepare (320 * 240);
        const MkFrame f = camera ({ sticker }, 11);
        const cam::Point p = finder.find (f.view, 2, colour, 1.0f, 0.0);
        check (p.confidence > 0.5f && std::abs (p.x - truthX) < 0.004f && std::abs (p.y - truthY) < 0.004f,
               "found at (%.4f, %.4f), truth (%.4f, %.4f), confidence %.2f", (double) p.x, (double) p.y, (double) truthX, (double) truthY, (double) p.confidence);

        finder.reset();
        const cam::Point dim = finder.find (camera ({ sticker }, 12, 0.6f).view, 2, colour, 1.0f, 0.0);
        check (dim.confidence > 0.0f && std::abs (dim.x - truthX) < 0.004f, "brightness x 0.6: found (confidence %.2f)", (double) dim.confidence);
        finder.reset();
        check (finder.find (camera ({ sticker }, 13, 1.0f, 10.0f).view, 2, colour, 1.0f, 0.0).confidence > 0.0f, "hue shifted by 10 degrees: found");
        finder.reset();
        check (finder.find (camera ({ sticker }, 14, 1.0f, 40.0f).view, 2, colour, 1.0f, 0.0).confidence == 0.0f, "hue shifted by 40 degrees: not found");
        finder.reset();
        check (finder.find (camera ({ sticker }, 15, 1.0f, 25.0f).view, 2, colour, 1.0f, 0.0).confidence == 0.0f, "hue shifted by 25 degrees: not found at tolerance 1");
        finder.reset();
        check (finder.find (camera ({ sticker }, 15, 1.0f, 25.0f).view, 2, colour, 2.0f, 0.0).confidence > 0.0f, "hue shifted by 25 degrees: found at tolerance 2");

        // the whole way: picked from the preview, found in the camera frame, also under dimmer light
        const std::vector<MkDisc> small { { (640.0 - 412.0) / 2.0, 80.0, 3.5, 80, 235, 90 } };   // the preview is mirrored and half size
        const MkFrame preview = mkFrame (320, 240, false, small, 16);
        const cam::Pick picked = cam::pickColour (preview.view, (float) (small[0].x + 0.5) / 320.0f, 80.5f / 240.0f);
        check (picked.colour.valid, "picked from the preview (problem %d)", (int) picked.problem);
        for (float brightness : { 1.0f, 0.6f })
        {
            finder.reset();
            const cam::Point q = finder.find (camera ({ sticker }, 17, brightness).view, 2, picked.colour, 1.0f, 0.0);
            check (q.confidence >= 0.3f && std::abs (q.x - truthX) < 0.004f && std::abs (q.y - truthY) < 0.004f,
                   "the picked colour finds the sticker at brightness x %.1f (confidence %.2f at %.3f, %.3f)",
                   (double) brightness, (double) q.confidence, (double) q.x, (double) q.y);
        }
    }

    {   // two stickers 0.4 apart: the tracked one keeps the marker, even against a bigger one that the scan
        // meets first; when it goes, the other takes over after two frames
        const MkDisc first { 456.0, 240.0, 7.0, 80, 235, 90 }, other { 456.0 - 256.0, 240.0, 8.0, 80, 235, 90 };   // 0.4 of the width
        cam::MarkerFinder finder;
        finder.prepare (320 * 240);
        const float firstX = 1.0f - 456.5f / 640.0f, otherX = 1.0f - 200.5f / 640.0f;
        double t = 0.0;
        cam::Point p = finder.find (camera ({ first }, 21).view, 2, colour, 1.0f, t);   // one sticker only at first
        for (int i = 0; i < 5; ++i)
        {
            t += 1.0 / 30.0;
            p = finder.find (camera ({ first, other }, 22 + (unsigned) i).view, 2, colour, 1.0f, t);
            check (p.confidence > 0.0f && std::abs (p.x - firstX) < 0.01f, "two stickers: the tracked one stays chosen (x %.3f)", (double) p.x);
        }
        t += 1.0 / 30.0;
        const cam::Point gone1 = finder.find (camera ({ other }, 30).view, 2, colour, 1.0f, t);
        t += 1.0 / 30.0;
        const cam::Point gone2 = finder.find (camera ({ other }, 31).view, 2, colour, 1.0f, t);
        check (gone1.confidence == 0.0f && gone2.confidence > 0.0f && std::abs (gone2.x - otherX) < 0.01f,
               "the tracked one gone: not found for one frame (%.2f), then the other (%.2f at %.3f)",
               (double) gone1.confidence, (double) gone2.confidence, (double) gone2.x);

        // a reflection for one frame, 0.5 away, while the sticker is lost: never chosen
        const MkDisc reflection { 456.0 - 320.0, 240.0, 7.0, 80, 235, 90 };
        cam::MarkerFinder f2;
        f2.prepare (320 * 240);
        t = 10.0;
        f2.find (camera ({ first }, 40).view, 2, colour, 1.0f, t);
        t += 1.0 / 30.0;
        const cam::Point flash = f2.find (camera ({ reflection }, 41).view, 2, colour, 1.0f, t);
        t += 1.0 / 30.0;
        const cam::Point back = f2.find (camera ({ first }, 42).view, 2, colour, 1.0f, t);
        check (flash.confidence == 0.0f && back.confidence > 0.0f && std::abs (back.x - firstX) < 0.01f,
               "a one-frame reflection 0.5 away is never chosen (%.2f), the sticker is back after it", (double) flash.confidence);

        // a reflection beside the visible sticker: the sticker stays chosen
        t += 1.0 / 30.0;
        const cam::Point beside = f2.find (camera ({ first, reflection }, 43).view, 2, colour, 1.0f, t);
        check (std::abs (beside.x - firstX) < 0.01f, "a reflection while the sticker is seen is not chosen (x %.3f)", (double) beside.x);

        // untracked and two equal blobs: found, but less sure
        cam::MarkerFinder f3;
        f3.prepare (320 * 240);
        const cam::Point both = f3.find (camera ({ first, other }, 44).view, 2, colour, 1.0f, 0.0);
        check (both.confidence > 0.0f && both.confidence < 0.65f, "two equal blobs, nothing tracked: confidence lowered (%.2f)", (double) both.confidence);
    }

    {   // no colour, no buffers, the colour everywhere
        cam::MarkerFinder finder;
        const MkFrame f = camera ({ sticker }, 50);
        check (finder.find (f.view, 2, colour, 1.0f, 0.0).confidence == 0.0f, "prepare() not called: nothing (and no crash)");
        finder.prepare (320 * 240);
        cam::MarkerColour none = colour;
        none.valid = false;
        check (finder.find (f.view, 2, none, 1.0f, 0.0).confidence == 0.0f, "no valid colour: confidence 0");

        MkFrame board = camera ({}, 51);   // a checkerboard of the colour on the grid: tens of thousands of labels
        for (int y = 0; y < 480; ++y)
            for (int x = 0; x < 640; ++x)
            {
                uint8_t* p = &board.data[((size_t) y * 640 + (size_t) x) * 4];
                if (((x / 2) + (y / 2)) % 2 == 0) { p[0] = 90; p[1] = 235; p[2] = 80; }
            }
        check (finder.find (board.view, 2, colour, 1.0f, 0.0).confidence == 0.0f, "the colour everywhere (more than 4096 labels): confidence 0");

        const MkFrame full = camera ({ { 320.0, 240.0, 1000.0, 80, 235, 90 } }, 52);   // one blob over the whole picture
        check (finder.find (full.view, 2, colour, 1.0f, 0.0).confidence == 0.0f, "one blob as big as the picture: no sticker");
        finder.reset();
        check (finder.find (f.view, 2, colour, 1.0f, 0.0).confidence > 0.0f, "afterwards the sticker is found again");
    }

    {   // speed: 100 frames of 640 x 480 within 200 ms (a loose bound against something quadratic)
        cam::MarkerFinder finder;
        finder.prepare (320 * 240);
        const MkFrame f = camera ({ sticker }, 60);
        float sum = 0.0f;
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < 100; ++i)
            sum += finder.find (f.view, 2, colour, 1.0f, i / 30.0).confidence;
        const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
        info ("marker finder: %.3f ms per 640 x 480 frame", ms / 100.0);
        check (ms < 200.0 && sum > 50.0f, "100 frames took %.1f ms (allowed 200)", ms);
    }
}
