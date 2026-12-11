// HostShot -- hostile-host editor-render verification (Dec 9, Victor).
//
// WHY THIS EXISTS: NuVox's "no knobs" bug (Dec 8) was verified fixed by
// source review, unit tests and FaceShot renders -- yet it (or its twin)
// still bit on a real Windows machine. FaceShot could not catch it because
// FaceShot politely calls resized() itself. This harness NEVER helps the
// editor: it drives the editor the way real hosts do, in two phases, and
// then PIXEL-CHECKS that every visible rotary knob actually drew gold knob
// pixels inside its own bounds. A knob with 0x0 bounds, a knob whose
// look-and-feel draws nothing, or a knob whose image silently fails all
// FAIL this harness (exit 1) instead of passing on a human's eyeball.
//
//   Phase A (standalone mimic): create the editor via
//   processor.createEditor() -- exactly what a VST3 host and the JUCE
//   standalone holder both call -- place it at the size it already has,
//   and NEVER resize it. (This is the Dec-8 failure sequence.)
//   Phase B (hostile VST3 host): resize the editor to a wrong size, then
//   to the design size, then to the design size again (a no-op resize,
//   which JUCE does not re-fire), ticking the message loop between steps.
//
// Pixel rule: inside each visible Slider's bounds (shrunk to the central
// disc), count "knob-gold" pixels (bright warm gold: R>140, G>95, B<130,
// R>B+35). The photographic knob art and the vector fallback knob are both
// gold; the panel behind an undrawn knob is near-black. A drawn knob
// scores thousands; an undrawn one scores ~0. Threshold: 250.
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

static int countKnobGold (const juce::Image& img, juce::Rectangle<int> r)
{
    int n = 0;
    r = r.getIntersection (img.getBounds());
    if (r.isEmpty()) return 0;
    juce::Image::BitmapData bd (img, juce::Image::BitmapData::readOnly);
    for (int y = r.getY(); y < r.getBottom(); ++y)
        for (int x = r.getX(); x < r.getRight(); ++x)
        {
            auto c = bd.getPixelColour (x, y);
            if (c.getRed() > 140 && c.getGreen() > 95 && c.getBlue() < 130
                && (int) c.getRed() > (int) c.getBlue() + 35)
                ++n;
        }
    return n;
}

static int checkKnobs (juce::AudioProcessorEditor& editor, const char* phase, const juce::File& shotOut)
{
    auto image = editor.createComponentSnapshot (editor.getLocalBounds(), false, 1.0f);
    if (image.isNull()) { std::printf ("HostShot[%s]: snapshot null\n", phase); return 1; }
    if (shotOut.getFullPathName().isNotEmpty())
    {
        juce::File f = shotOut; f.deleteFile();
        juce::PNGImageFormat png;
        std::unique_ptr<juce::FileOutputStream> stream (f.createOutputStream());
        if (stream != nullptr) png.writeImageToStream (image, *stream);
    }
    int sliders = 0, failed = 0;
    for (auto* child : editor.getChildren())
    {
        auto* s = dynamic_cast<juce::Slider*> (child);
        if (s == nullptr || ! s->isVisible()) continue;
        ++sliders;
        auto b = s->getBounds();
        // sample the central disc of the slider (knob body lives there)
        auto disc = b.reduced (b.getWidth() / 4, b.getHeight() / 4);
        int gold = b.isEmpty() ? 0 : countKnobGold (image, disc);
        bool ok = gold >= 250;
        if (! ok) ++failed;
        std::printf ("HostShot[%s]: slider #%d bounds=%d,%d %dx%d knobGold=%d %s\n",
                     phase, sliders, b.getX(), b.getY(), b.getWidth(), b.getHeight(),
                     gold, ok ? "OK" : "FAIL");
    }
    std::printf ("HostShot[%s]: %d visible sliders, %d FAILED\n", phase, sliders, failed);
    if (sliders != 19) { std::printf ("HostShot[%s]: expected 19 visible knob sliders, got %d\n", phase, sliders); ++failed; }
    return failed;
}

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;
    juce::File outDir = argc > 1 ? juce::File (juce::String (argv[1])) : juce::File::getCurrentWorkingDirectory();
    outDir.createDirectory();

    NuVoxProcessor processor;
    processor.setPlayConfigDetails (2, 2, 48000.0, 512);
    processor.prepareToPlay (48000.0, 512);

    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
    if (editor == nullptr) { std::printf ("HostShot: createEditor returned null\n"); return 1; }

    int failures = 0;

    // ---- Phase A: standalone mimic -- no resize, ever. -------------------
    editor->setBounds (0, 0, editor->getWidth(), editor->getHeight());
    juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
    failures += checkKnobs (*editor, "A-no-resize", outDir.getChildFile ("hostshot-phaseA.png"));

    // ---- Phase B: hostile host resizes. ----------------------------------
    editor->setSize (640, 400);                       // wrong size first
    juce::MessageManager::getInstance()->runDispatchLoopUntil (120);
    editor->setSize (1240, 800);                      // then the design size
    juce::MessageManager::getInstance()->runDispatchLoopUntil (120);
    editor->setSize (1240, 800);                      // no-op: JUCE won't re-fire resized()
    juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
    failures += checkKnobs (*editor, "B-hostile-resize", outDir.getChildFile ("hostshot-phaseB.png"));

    std::printf ("HostShot: %s (%d failures)\n", failures == 0 ? "ALL PASS" : "FAIL", failures);
    return failures == 0 ? 0 : 1;
}
