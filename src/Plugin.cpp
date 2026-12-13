#include <JuceHeader.h>
using namespace juce;

struct Def { const char* id; const char* name; float lo, hi; };
static const Def defs[] = {
 {"tune","Tune",0,1},{"air","Air",0,12},{"grit","Grit",0,1},{"punch","Punch",0,1},{"space","Space",0,1},
 {"speed","Retune ms",0,120},{"lowcut","Low cut",40,600},{"highcut","High cut",2500,20000},{"mud","Mud cut",0,9},
 {"presence","Presence",-3,9},{"deess","De-ess",0,1},{"delay","Delay",0,.6f},{"time","Delay ms",60,700},
 {"feedback","Feedback",0,.8f},{"size","Room size",0,1},{"gate","Gate dB",-80,-30},{"output","Output dB",-18,12}};
constexpr int N = (int) std::size(defs);
struct Preset { const char* name; float v[N]; };
static const Preset presets[] = {
 //                 tune air grit punch space speed low  high  mud pres dees dly time fb  size gate out
 {"OsamaSon-type", {1,  7, .45f, .8f, .12f,  0, 120, 18000, 4, 4, .5f, .10f, 180, .2f, .3f, -55, -2}},
 {"Nettspend-type",{1,  5, .65f, .85f,.2f,   2, 140, 15000, 3, 5, .5f, .15f, 230, .3f, .4f, -55, -3}},
 {"Che-type",      {.9f,3, .85f, .9f, .1f,   5, 110, 14000, 4, 3, .6f, .08f, 150, .2f, .2f, -52, -5}},
 {"Lucy-type",     {.9f,9, .15f, .55f,.45f, 15, 130, 20000, 3, 2, .6f, .22f, 360, .4f, .7f, -60, -1}},
 {"Bleood-type",   {1,  2, .35f, .65f,.55f,  8, 100,  9000, 2, 1, .4f, .28f, 420, .5f, .85f,-60, -1}},
 {"Yeat-type",     {1,  4, .3f,  .75f,.25f,  0,  90, 16000, 3, 3, .5f, .18f, 300, .35f,.5f, -55, -2}},
 {"Phone",         {.8f,0, .5f,  .7f, .1f,  10, 450,  3200, 0, 6, .2f, .10f, 200, .2f, .3f, -55, -2}}};

class Vox : public AudioProcessor {
public:
  AudioProcessorValueTreeState state;
  std::atomic<float> meter {0};
  Vox() : AudioProcessor(BusesProperties().withInput("In", AudioChannelSet::stereo()).withOutput("Out", AudioChannelSet::stereo())),
          state(*this, nullptr, "UGVOX", layout()) { load(0); }
  static AudioProcessorValueTreeState::ParameterLayout layout() {
    AudioProcessorValueTreeState::ParameterLayout l;
    for (auto& d : defs) l.add(std::make_unique<AudioParameterFloat>(ParameterID{d.id,1}, d.name, NormalisableRange<float>(d.lo,d.hi), d.lo));
    l.add(std::make_unique<AudioParameterChoice>(ParameterID{"key",1}, "Key", StringArray{"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"}, 0));
    l.add(std::make_unique<AudioParameterChoice>(ParameterID{"scale",1}, "Scale", StringArray{"Chromatic","Major","Minor"}, 0));
    l.add(std::make_unique<AudioParameterBool>(ParameterID{"auto",1}, "Auto level", true));
    return l;
  }
  void load(int i) {
    for (int k = 0; k < N; ++k) { auto* p = state.getParameter(defs[k].id); p->setValueNotifyingHost(p->convertTo0to1(presets[i].v[k])); }
  }
  float get(const char* id) const { return state.getRawParameterValue(id)->load(); }

  void prepareToPlay(double s, int) override {
    sr = (float) s; win = int(sr * .03f);
    ring.assign(8192, 0); hist.assign(2048, 0); echo.assign(size_t(sr), 0);
    for (auto& f : eq) { *f.coefficients = dsp::IIR::ArrayCoefficients<float>::makeAllPass(sr, 1000); f.reset(); }
    reverb.setSampleRate(s); reverb.reset();
    w = h = e = count = 0; phase = 0; ratio = target = 1; level = .02f; env = gateGain = sEnv = lp = 0;
    setLatencySamples(win / 2);
  }
  void releaseResources() override {}

  // normalised autocorrelation pitch detector
  float detect() {
    int lo = int(sr / 800), hi = jmin(int(sr / 70), 1023); float c[1024] {}, best = 0;
    for (int lag = lo; lag <= hi; ++lag) {
      float a = 0, m = 1e-9f;
      for (int i = 0; i < 1024; i += 2) { float x = hist[size_t((h+i)&2047)], y = hist[size_t((h+i+lag)&2047)]; a += x*y; m += x*x+y*y; }
      c[lag] = 2*a/m; best = jmax(best, c[lag]);
    }
    if (best < .6f) return 0;
    for (int lag = lo+1; lag < hi; ++lag)
      if (c[lag] > .9f*best && c[lag] >= c[lag-1] && c[lag] >= c[lag+1]) return sr / lag;
    return 0;
  }
  float snap(float hz) {
    float note = 69 + 12*std::log2(hz/440.f); int key = (int) get("key"), sc = (int) get("scale");
    static const int masks[] = {0xFFF, 0xAB5, 0x5AD};
    float best = note, dist = 99;
    for (int n = int(note)-2; n <= int(note)+3; ++n)
      if ((masks[sc] >> ((n - key + 120) % 12)) & 1) if (std::abs(n-note) < dist) { dist = std::abs(n-note); best = (float) n; }
    return std::pow(2.f, (best-note)/12.f);
  }
  float tap(float d) {
    float pos = (float) w - d - 2; while (pos < 0) pos += 8192;
    int i = (int) pos; float f = pos - i;
    return ring[size_t(i&8191)]*(1-f) + ring[size_t((i+1)&8191)]*f;
  }

  void processBlock(AudioBuffer<float>& buf, MidiBuffer&) override {
    ScopedNoDenormals nd;
    const int n = buf.getNumSamples();
    auto* L = buf.getWritePointer(0); auto* R = buf.getWritePointer(1);
    using C = dsp::IIR::ArrayCoefficients<float>;
    *eq[0].coefficients = C::makeHighPass(sr, get("lowcut"));
    *eq[1].coefficients = C::makePeakFilter(sr, 350, .9f, Decibels::decibelsToGain(-get("mud")));
    *eq[2].coefficients = C::makePeakFilter(sr, 3500, .8f, Decibels::decibelsToGain(get("presence")));
    *eq[3].coefficients = C::makeHighShelf(sr, 9000, .7f, Decibels::decibelsToGain(get("air")));
    *eq[4].coefficients = C::makeLowPass(sr, jmin(get("highcut"), sr*.45f));
    const float tune = get("tune"), punch = get("punch"), grit = get("grit"), dess = get("deess");
    const float glide = 1 - std::exp(-1.f / (sr * (get("speed")*.001f + .001f)));
    const float thr = -12 - 24*punch, ratioC = 2 + 6*punch, gateT = Decibels::decibelsToGain(get("gate"));
    const float atk = std::exp(-1/(sr*.003f)), rel = std::exp(-1/(sr*.09f));
    const float drive = 1 + 14*grit, out = Decibels::decibelsToGain(get("output"));
    const float dMix = get("delay"), fb = get("feedback");
    const int dLen = jlimit(1, (int) echo.size()-1, int(get("time")*.001f*sr));
    const bool autoLv = get("auto") > .5f;

    for (int s = 0; s < n; ++s) {
      float x = .5f*(L[s]+R[s]);
      // auto level toward about -18 dB, frozen during silence
      if (std::abs(x) > gateT) level += (x*x - level) / (sr*.5f);
      if (autoLv) x *= jlimit(.25f, 8.f, .125f / (std::sqrt(level) + 1e-6f));
      gateGain += ((std::abs(.5f*(L[s]+R[s])) > gateT ? 1.f : 0.f) - gateGain) * .002f;
      x *= jmin(1.f, gateGain*3);

      ring[size_t(w)] = x; hist[size_t(h)] = x; h = (h+1) & 2047;
      if (++count >= 512) { count = 0; float hz = detect(); target = hz > 0 ? std::pow(snap(hz), tune) : 1.f; }
      ratio += (target - ratio) * glide;
      phase += (1 - ratio) / win; phase -= std::floor(phase);
      float p2 = phase + .5f; p2 -= std::floor(p2);
      float g = std::sin(MathConstants<float>::pi * phase); g *= g;
      x = tap(phase*win)*g + tap(p2*win)*(1-g);
      w = (w+1) & 8191;

      for (int k = 0; k < 3; ++k) x = eq[k].processSample(x);
      float a = std::abs(x); env = a > env ? atk*env + (1-atk)*a : rel*env + (1-rel)*a;
      float over = Decibels::gainToDecibels(env) - thr;
      if (over > 0) x *= Decibels::decibelsToGain(-over*(1 - 1/ratioC));
      x *= Decibels::decibelsToGain(-thr*.4f);
      x = eq[3].processSample(x);
      lp += (x - lp) * jmin(1.f, 6.2832f*6000/sr); float hf = x - lp;
      sEnv = jmax(std::abs(hf), sEnv*rel);
      if (sEnv > .1f) x -= hf * dess * (1 - .1f/sEnv);
      if (grit > 0) x += grit * (std::tanh(drive*x)/std::sqrt(drive) - x);
      x = eq[4].processSample(x);

      float d = echo[size_t((e - dLen + (int) echo.size()) % (int) echo.size())];
      echo[size_t(e)] = x + d*fb; e = (e+1) % (int) echo.size();
      L[s] = R[s] = x + d*dMix;
    }
    meter.store(buf.getMagnitude(0, n));
    Reverb::Parameters rp; const float sp = get("space");
    rp.roomSize = get("size"); rp.wetLevel = sp*.35f; rp.dryLevel = .5f; rp.width = 1; rp.damping = .5f;
    reverb.setParameters(rp); reverb.processStereo(L, R, n);
    for (int c = 0; c < 2; ++c) { auto* d = buf.getWritePointer(c); for (int s = 0; s < n; ++s) d[s] = std::tanh(d[s]*out); }
  }

  AudioProcessorEditor* createEditor() override;
  bool hasEditor() const override { return true; }
  bool isBusesLayoutSupported(const BusesLayout& b) const override {
    return b.getMainOutputChannelSet() == AudioChannelSet::stereo() && b.getMainInputChannelSet() == AudioChannelSet::stereo(); }
  const String getName() const override { return "UG Vox"; }
  bool acceptsMidi() const override { return false; }
  bool producesMidi() const override { return false; }
  double getTailLengthSeconds() const override { return 5; }
  int getNumPrograms() override { return 1; }
  int getCurrentProgram() override { return 0; }
  void setCurrentProgram(int) override {}
  const String getProgramName(int) override { return {}; }
  void changeProgramName(int, const String&) override {}
  void getStateInformation(MemoryBlock& m) override { if (auto x = state.copyState().createXml()) copyXmlToBinary(*x, m); }
  void setStateInformation(const void* d, int s) override { if (auto x = getXmlFromBinary(d, s)) state.replaceState(ValueTree::fromXml(*x)); }
private:
  std::vector<float> ring, hist, echo;
  dsp::IIR::Filter<float> eq[5];
  Reverb reverb;
  float sr = 44100, phase = 0, ratio = 1, target = 1, level = .02f, env = 0, gateGain = 0, sEnv = 0, lp = 0;
  int w = 0, h = 0, e = 0, count = 0, win = 1323;
};

static const Colour shell(0xff0e5560), deep(0xff08333b), cream(0xfff2e8cf), orange(0xffff7a1a), ink(0xff10262a);
struct Look : LookAndFeel_V4 {
  Look() {
    setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour(Slider::textBoxTextColourId, ink);
    setColour(ComboBox::backgroundColourId, deep); setColour(TextButton::buttonColourId, deep);
    setColour(TextButton::buttonOnColourId, orange); setColour(TextButton::textColourOnId, ink);
    setColour(TextButton::textColourOffId, cream);
  }
  void drawRotarySlider(Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider&) override {
    auto r = Rectangle<int>(x,y,w,h).toFloat(); float rad = jmin(r.getWidth(), r.getHeight())*.5f - 5;
    auto c = r.getCentre(); float a = a0 + pos*(a1-a0);
    Path back, arc; back.addCentredArc(c.x,c.y,rad,rad,0,a0,a1,true); arc.addCentredArc(c.x,c.y,rad,rad,0,a0,a,true);
    g.setColour(ink.withAlpha(.18f)); g.strokePath(back, PathStrokeType(5));
    g.setColour(orange); g.strokePath(arc, PathStrokeType(5));
    g.setColour(ink); g.fillEllipse(Rectangle<float>(rad*1.45f, rad*1.45f).withCentre(c));
    g.setColour(cream); g.drawLine({c.getPointOnCircumference(rad*.25f,a), c.getPointOnCircumference(rad*.65f,a)}, 3);
  }
};

class Editor : public AudioProcessorEditor, private Timer {
public:
  Editor(Vox& v) : AudioProcessorEditor(v), vox(v) {
    setLookAndFeel(&look);
    for (int i = 0; i < N; ++i) {
      auto& s = knobs[i]; s.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
      s.setTextBoxStyle(Slider::TextBoxBelow, false, 64, 14); addAndMakeVisible(s);
      att[i] = std::make_unique<AudioProcessorValueTreeState::SliderAttachment>(vox.state, defs[i].id, s);
      s.setNumDecimalPlacesToDisplay(defs[i].hi <= 1 ? 2 : 0); s.updateText();
    }
    for (int i = 0; i < NP; ++i) {
      auto& b = pads[i]; b.setButtonText(String(presets[i].name).replace("-type", ""));
      b.setClickingTogglesState(true); b.setRadioGroupId(1); addAndMakeVisible(b);
      b.onClick = [this, i] { if (pads[i].getToggleState()) { vox.load(i); current = presets[i].name; repaint(); } };
    }
    key.addItemList({"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"}, 1);
    scale.addItemList({"Chromatic","Major","Minor"}, 1);
    ka = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment>(vox.state, "key", key);
    sa = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment>(vox.state, "scale", scale);
    autoBtn.setClickingTogglesState(true);
    aa = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment>(vox.state, "auto", autoBtn);
    save.onClick = [this] { choose(true); }; open.onClick = [this] { choose(false); };
    for (Component* c : std::initializer_list<Component*>{&key,&scale,&autoBtn,&save,&open}) addAndMakeVisible(c);
    setSize(900, 620); startTimerHz(30);
  }
  ~Editor() override { setLookAndFeel(nullptr); }
  void choose(bool saving) {
    chooser = std::make_unique<FileChooser>(saving ? "Save preset" : "Open preset", File::getSpecialLocation(File::userDocumentsDirectory), "*.ugvox");
    int flags = saving ? FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting : FileBrowserComponent::openMode;
    chooser->launchAsync(flags | FileBrowserComponent::canSelectFiles, [this, saving](const FileChooser& fc) {
      auto f = fc.getResult(); if (f == File()) return;
      if (saving) { if (auto x = vox.state.copyState().createXml()) x->writeTo(f.withFileExtension("ugvox")); }
      else if (auto x = parseXML(f)) vox.state.replaceState(ValueTree::fromXml(*x));
    });
  }
  void timerCallback() override { shown = jmax(vox.meter.load(), shown*.85f); repaint(20, 58, 860, 120); }
  void box(Graphics& g, Rectangle<float> r, const String& title) {
    g.setColour(cream); g.fillRoundedRectangle(r, 10);
    g.setColour(ink); g.setFont(FontOptions(15, Font::bold));
    g.drawText(title, r.removeFromTop(26).reduced(12, 0), Justification::centredLeft);
  }
  void paint(Graphics& g) override {
    g.fillAll(shell);
    g.setColour(cream); g.setFont(FontOptions("Arial Black", 30, Font::plain)); g.drawText("UG VOX", 20, 10, 200, 40, Justification::left);
    g.setColour(deep); g.fillRoundedRectangle(20, 58, 860, 120, 14);
    // live wave, driven by your vocal level
    Path p; float t = (float) Time::getMillisecondCounterHiRes()*.006f, amp = 4 + jmin(1.f, shown*2)*42;
    for (int x = 0; x <= 560; x += 4) {
      float y = 130 + std::sin(x*.05f + t)*std::sin(x*MathConstants<float>::pi/560)*amp;
      if (x == 0) p.startNewSubPath(160, y); else p.lineTo(160.f + x, y);
    }
    g.setColour(orange); g.strokePath(p, PathStrokeType(3));
    g.setColour(cream); g.setFont(FontOptions(20, Font::bold)); g.drawText(current, 160, 68, 560, 26, Justification::centred);
    // mascot: a little speaker box whose mouth moves with you
    g.setColour(orange); g.fillRoundedRectangle(52, 76, 84, 84, 16);
    g.setColour(ink); g.fillEllipse(68, 92, 14, 18); g.fillEllipse(106, 92, 14, 18);
    float m = 5 + jmin(1.f, shown*2)*28; g.fillEllipse(94 - 20, 136 - m*.5f, 40, m);
    const char* titles[] = {"Tone", "Echo and room", "Clean up"};
    for (int i = 0; i < 3; ++i) box(g, {20.f + i*290, 382, 280, 222}, titles[i]);
    box(g, {20, 228, 860, 144}, "Main");
    g.setColour(ink); g.setFont(FontOptions(12, Font::bold));
    for (int i = 0; i < N; ++i) g.drawText(defs[i].name, knobs[i].getX(), knobs[i].getY()-13, knobs[i].getWidth(), 13, Justification::centred);
  }
  void resized() override {
    key.setBounds(430,16,60,28); scale.setBounds(496,16,104,28); autoBtn.setBounds(606,16,90,28);
    save.setBounds(702,16,86,28); open.setBounds(794,16,86,28);
    for (int i = 0; i < NP; ++i) pads[i].setBounds(20 + i*123, 188, 118, 30);
    for (int i = 0; i < 5; ++i) knobs[i].setBounds(30 + i*170, 256, 160, 112);
    const int groups[3][4] = {{6,8,9,7}, {11,12,13,14}, {5,15,10,16}};
    for (int m = 0; m < 3; ++m) for (int k = 0; k < 4; ++k)
      knobs[groups[m][k]].setBounds(30 + m*290 + (k%2)*135, 422 + (k/2)*94, 125, 76);
  }
private:
  static constexpr int NP = (int) std::size(presets);
  Vox& vox; Look look; Slider knobs[N]; TextButton pads[NP]; ComboBox key, scale; String current = "Pick a preset"; float shown = 0;
  TextButton autoBtn{"Auto level"}, save{"Save"}, open{"Open"}; std::unique_ptr<FileChooser> chooser;
  std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> att[N];
  std::unique_ptr<AudioProcessorValueTreeState::ComboBoxAttachment> ka, sa;
  std::unique_ptr<AudioProcessorValueTreeState::ButtonAttachment> aa;
};
AudioProcessorEditor* Vox::createEditor() { return new Editor(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Vox(); }
