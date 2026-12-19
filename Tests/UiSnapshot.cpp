#include <cmath>
#include <cstdio>
#include <filesystem>

#include <juce_events/juce_events.h>
#include <juce_graphics/juce_graphics.h>

#include "plugin/PluginEditor.h"
#include "plugin/PluginProcessor.h"

namespace
{
void set_param(juce::AudioProcessorValueTreeState& ap, const juce::String& id, float plain_val)
{
  if (auto* p = ap.getParameter(id))
    p->setValueNotifyingHost(p->convertTo0to1(plain_val));
}

void feed_signal(namevo::plugin::NamEvoAudioProcessor& proc, int blocks = 36, float amp = 0.24f)
{
  juce::AudioBuffer<float> buf(2, 256);
  juce::MidiBuffer midi;
  for (int blk = 0; blk < blocks; ++blk)
  {
    for (int i = 0; i < 256; ++i)
    {
      const float t = static_cast<float>(blk * 256 + i);
      const float v = amp * (0.65f * std::sin(0.032f * t) + 0.35f * std::sin(0.097f * t));
      buf.setSample(0, i, v);
      buf.setSample(1, i, v * 0.92f);
    }
    proc.processBlock(buf, midi);
  }
}

void save_snapshot(namevo::plugin::NamEvoAudioProcessorEditor& ed, const juce::File& out_file, int scale = 2)
{
  const int w = 1120;
  const int h = 640;
  ed.setResizable(false, false);
  ed.setSize(w, h);
  juce::Image img(juce::Image::ARGB, w * scale, h * scale, true);
  {
    juce::Graphics g(img);
    g.addTransform(juce::AffineTransform::scale(static_cast<float>(scale)));
    ed.paintEntireComponent(g, false);
  }
  out_file.getParentDirectory().createDirectory();
  out_file.deleteFile();
  juce::FileOutputStream os(out_file);
  if (os.openedOk())
  {
    juce::PNGImageFormat png;
    png.writeImageToStream(img, os);
    std::printf("Wrote snapshot (%dx%d): %s\n",
                w * scale, h * scale, out_file.getFullPathName().toRawUTF8());
    std::fflush(stdout);
  }
}

// Create lightweight valid .nam (Linear) and .wav (16-bit PCM) files in temp dir for crisp demo names.
juce::String write_demo_nam(const juce::File& dir, const juce::String& filename)
{
  dir.createDirectory();
  const auto f = dir.getChildFile(filename);
  const char* json =
      R"({"version":"0.6.0","architecture":"Linear","sample_rate":48000.0,)"
      R"("config":{"receptive_field":4,"bias":false,"in_channels":1,"out_channels":1},)"
      R"("weights":[0.92,0.06,-0.02,0.01]})";
  f.replaceWithText(json);
  return f.getFullPathName();
}

juce::String write_demo_ir(const juce::File& dir, const juce::String& filename)
{
  dir.createDirectory();
  const auto f = dir.getChildFile(filename);
  // Minimal valid 48 kHz mono 16-bit PCM WAV (64-sample decaying impulse)
  constexpr uint32_t kN = 64;
  constexpr uint32_t kDataBytes = kN * 2;
  constexpr uint32_t kRiffSize = 36 + kDataBytes;
  juce::MemoryBlock mb;
  auto u32 = [&](uint32_t v) { mb.append(&v, 4); };
  auto u16 = [&](uint16_t v) { mb.append(&v, 2); };
  mb.append("RIFF", 4); u32(kRiffSize); mb.append("WAVE", 4);
  mb.append("fmt ", 4); u32(16); u16(1); u16(1); u32(48000); u32(96000); u16(2); u16(16);
  mb.append("data", 4); u32(kDataBytes);
  for (uint32_t i = 0; i < kN; ++i)
  {
    const float env = std::exp(-static_cast<float>(i) * 0.14f);
    const float s = (i == 0 ? 0.9f : 0.35f * env * std::cos(static_cast<float>(i) * 0.55f));
    const int16_t pcm = static_cast<int16_t>(std::clamp(s, -1.0f, 1.0f) * 30000.0f);
    mb.append(&pcm, 2);
  }
  f.replaceWithData(mb.getData(), mb.getSize());
  return f.getFullPathName();
}
} // namespace

int main(int argc, char** argv)
{
  juce::ScopedJuceInitialiser_GUI juce_init;

  const juce::File out_dir = (argc > 1)
      ? juce::File(argv[1])
      : juce::File::getCurrentWorkingDirectory().getChildFile("docs").getChildFile("screenshots");

  const juce::File demo_dir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                  .getChildFile("NAM A2 Captures");
  const juce::String nam_a = write_demo_nam(demo_dir, "5150 III Red - High Gain.nam");
  const juce::String nam_b = write_demo_nam(demo_dir, "Mesa Dual Rec - Modern.nam");
  const juce::String ir_a = write_demo_ir(demo_dir, "Mesa 4x12 V30 SM57.wav");
  const juce::String ir_b = write_demo_ir(demo_dir, "Marshall 1960A Greenback.wav");

  namevo::plugin::NamEvoAudioProcessor proc;
  proc.prepareToPlay(48000.0, 256);

  namevo::plugin::NamEvoAudioProcessorEditor ed(proc);
  auto& ap = proc.apvts();

  // Configure Shot 1: Gate -> Parallel Stereo Split -> Dual NAM Amp + IR Cab
  proc.apply_template(namevo::plugin::RigTemplate::SingleAmpCab);
  set_param(ap, "stereo_input", 0.0f);
  set_param(ap, "split_mode", 1.0f); // Y-Split
  set_param(ap, "split_col", 1.0f);  // Split right after Gate (col 0)
  set_param(ap, "merge_col", 3.0f);  // Merge after col 1 (NAM) + col 2 (IR)
  set_param(ap, "merge_pan_a", -0.85f);
  set_param(ap, "merge_pan_b", 0.85f);

  // Row 0: [0]=Gate (Active), [1]=NAM (Active), [2]=IR (Active)
  set_param(ap, proc.slot_param_id(0, 0, "en"), 1.0f);
  set_param(ap, proc.slot_param_id(0, 0, "kind"), 2.0f); // Gate
  set_param(ap, proc.slot_param_id(0, 0, "gate_bypass"), 0.0f); // 0.0 = Active (not bypassed)
  set_param(ap, proc.slot_param_id(0, 1, "en"), 1.0f);
  set_param(ap, proc.slot_param_id(0, 1, "kind"), 0.0f); // NAM
  set_param(ap, proc.slot_param_id(0, 1, "nam_bypass"), 0.0f);
  set_param(ap, proc.slot_param_id(0, 1, "nam_os"), 1.0f); // 2x oversampling
  set_param(ap, proc.slot_param_id(0, 1, "nam_tight_on"), 1.0f);
  set_param(ap, proc.slot_param_id(0, 1, "nam_bass"), 1.5f);
  set_param(ap, proc.slot_param_id(0, 1, "nam_mid"), 2.0f);
  set_param(ap, proc.slot_param_id(0, 1, "nam_treble"), 1.0f);
  set_param(ap, proc.slot_param_id(0, 2, "en"), 1.0f);
  set_param(ap, proc.slot_param_id(0, 2, "kind"), 1.0f); // IR
  set_param(ap, proc.slot_param_id(0, 2, "ir_bypass"), 0.0f);

  // Row 1 (parallel stereo branch): [1]=NAM, [2]=IR
  set_param(ap, proc.slot_param_id(1, 0, "en"), 0.0f);
  set_param(ap, proc.slot_param_id(1, 1, "en"), 1.0f);
  set_param(ap, proc.slot_param_id(1, 1, "kind"), 0.0f);
  set_param(ap, proc.slot_param_id(1, 1, "nam_bypass"), 0.0f);
  set_param(ap, proc.slot_param_id(1, 2, "en"), 1.0f);
  set_param(ap, proc.slot_param_id(1, 2, "kind"), 1.0f);
  set_param(ap, proc.slot_param_id(1, 2, "ir_bypass"), 0.0f);

  proc.load_nam_async(0, 1, nam_a);
  proc.load_nam_async(1, 1, nam_b);
  proc.load_ir_async(0, 2, ir_a);
  proc.load_ir_async(1, 2, ir_b);

  // Single MessageManager dispatch loop with timed steps (avoids JUCE's one-shot stopDispatchLoop gotcha).
  juce::Timer::callAfterDelay(800, [&]
  {
    // Shot 1: Hero Stereo Split Rig
    feed_signal(proc, 40, 0.25f);
    ed.set_snapshot_view(namevo::ui::InspectorTarget::Slot, 0, 1, namevo::ui::OverlayKind::None, "Dual Stereo Rig");
    save_snapshot(ed, out_dir.getChildFile("hero_stereo_chain.png"));

    // Shot 3 (quick): Local Files Browser
    ed.set_snapshot_view(namevo::ui::InspectorTarget::Slot, 0, 1, namevo::ui::OverlayKind::Library, "Dual Stereo Rig");
    save_snapshot(ed, out_dir.getChildFile("local_browser.png"));

    // Open TONE3000 Cloud Browser and poll until tones + thumbnails finish loading (up to 15 s).
    ed.set_snapshot_view(namevo::ui::InspectorTarget::Slot, 0, 1, namevo::ui::OverlayKind::Tone3000, "Dual Stereo Rig");

    struct T3kWaiter : juce::Timer
    {
      T3kWaiter(namevo::plugin::NamEvoAudioProcessor& p, namevo::plugin::NamEvoAudioProcessorEditor& e,
                juce::AudioProcessorValueTreeState& a, juce::File od, juce::File dd,
                juce::String na, juce::String nb, juce::String ia, juce::String ib)
          : proc(p), ed(e), ap(a), out_dir(std::move(od)), demo_dir(std::move(dd)),
            nam_a(std::move(na)), nam_b(std::move(nb)), ir_a(std::move(ia)), ir_b(std::move(ib)) {}
      namevo::plugin::NamEvoAudioProcessor& proc;
      namevo::plugin::NamEvoAudioProcessorEditor& ed;
      juce::AudioProcessorValueTreeState& ap;
      juce::File out_dir;
      juce::File demo_dir;
      juce::String nam_a, nam_b, ir_a, ir_b;
      int ticks = 0;
      int post_load_ticks = 0;

      void timerCallback() override
      {
        ++ticks;
        const bool loaded = ed.snapshot_t3k_loaded();
        const int thumbs = ed.snapshot_t3k_thumb_count();
        if (loaded)
          ++post_load_ticks;
        if ((loaded && (thumbs >= 6 || post_load_ticks >= 12)) || ticks >= 60)
        {
          stopTimer();
          std::printf("T3K ready after %d ticks (loaded=%d, thumbs=%d, status='%s')\n",
                      ticks, loaded ? 1 : 0, thumbs, ed.snapshot_t3k_status().toRawUTF8());
          std::fflush(stdout);
          ed.refresh_state();
          ed.set_snapshot_preset_name("Dual Stereo Rig");
          save_snapshot(ed, out_dir.getChildFile("t3k_browser.png"));

          // Configure Shot 4: True Stereo Mode (IN L / IN R) + Stereo Output Mixer
          proc.apply_template(namevo::plugin::RigTemplate::DualStereoAmp);
          set_param(ap, "stereo_input", 1.0f);
          set_param(ap, "st_out_width", 1.15f);
          for (int row = 0; row < 2; ++row)
          {
            set_param(ap, proc.slot_param_id(row, 0, "en"), 1.0f);
            set_param(ap, proc.slot_param_id(row, 0, "kind"), 2.0f);
            set_param(ap, proc.slot_param_id(row, 0, "gate_bypass"), 0.0f);
            set_param(ap, proc.slot_param_id(row, 1, "en"), 1.0f);
            set_param(ap, proc.slot_param_id(row, 1, "kind"), 0.0f);
            set_param(ap, proc.slot_param_id(row, 1, "nam_bypass"), 0.0f);
            set_param(ap, proc.slot_param_id(row, 2, "en"), 1.0f);
            set_param(ap, proc.slot_param_id(row, 2, "kind"), 1.0f);
            set_param(ap, proc.slot_param_id(row, 2, "ir_bypass"), 0.0f);
          }
          proc.load_nam_async(0, 1, nam_a);
          proc.load_nam_async(1, 1, nam_b);
          proc.load_ir_async(0, 2, ir_a);
          proc.load_ir_async(1, 2, ir_b);

          juce::Timer::callAfterDelay(800, [this]
          {
            feed_signal(proc, 40, 0.25f);
            ed.set_snapshot_view(namevo::ui::InspectorTarget::OutputCalib, 0, 0, namevo::ui::OverlayKind::None, "True Stereo L/R");
            save_snapshot(ed, out_dir.getChildFile("stereo_mixer.png"));
            demo_dir.deleteRecursively();
            juce::MessageManager::getInstance()->stopDispatchLoop();
            delete this;
          });
        }
      }
    };
    auto* waiter = new T3kWaiter(proc, ed, ap, out_dir, demo_dir, nam_a, nam_b, ir_a, ir_b);
    waiter->startTimer(250);
  });

  juce::MessageManager::getInstance()->runDispatchLoop();
  return 0;
}
