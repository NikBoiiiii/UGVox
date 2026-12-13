#include <JuceHeader.h>
using namespace juce;

struct Def { const char* id; const char* name; float lo, hi; };
static const Def defs[] = {
 {"tune","Tune",0,1},{"air","Air",0,12},{"grit","Grit",0,1},{"punch","Punch",0,1},{"space","Space",0,1},
 {"speed","Retune ms",0,120},{"lowcut","Low cut",40,600},{"highcut","High cut",2500,20000},{"mud","Mud cut",0,9},
 {"presence","Presence",-3,9},{"deess","De-ess",0,1},{"delay","Delay",0,.6f},{"time","Delay ms",60,700},
 {"feedback","Feedback",0,.8f},{"size","Room size",0,1},{"gate","Gate dB",-80,-30},{"output","Output dB",-18,12},{"dbl","Double",0,1},{"duck","Duck FX",0,1},{"crush","Crush",0,1}};
constexpr int N = (int) std::size(defs);
struct Preset { const char* name; float v[N]; };
static const Preset presets[] = {
 {"OsamaSon", {1,7,.5f,.8f,.1f,0,130,17000,4,4,.55f,.09f,170,.2f,.3f,-55,-3,.15f,.6f,.05f}},
 {"Nettspend", {1,5,.65f,.85f,.2f,0,150,15000,3,5,.55f,.14f,230,.3f,.4f,-55,-3,.2f,.5f,.12f}},
 {"Che", {.95f,3,.85f,.9f,.08f,3,120,14000,4,3,.65f,.07f,150,.2f,.2f,-52,-5,.1f,.5f,.1f}},
 {"Ken Carson", {1,6,.6f,.85f,.15f,0,140,16000,4,4,.6f,.12f,200,.25f,.35f,-55,-3,.35f,.6f,0}},
 {"Destroy Lonely", {1,5,.3f,.7f,.4f,5,120,15000,3,3,.5f,.25f,380,.45f,.65f,-58,-2,.3f,.7f,0}},
 {"Playboi Carti", {.85f,8,.25f,.75f,.18f,12,180,18000,4,5,.6f,.1f,190,.2f,.35f,-55,-2,.2f,.5f,0}},
 {"Yeat", {1,4,.35f,.75f,.25f,0,90,16000,3,3,.5f,.18f,300,.35f,.5f,-55,-2,.45f,.6f,0}},
 {"Summrs", {1,8,.2f,.6f,.4f,6,140,19000,3,3,.6f,.24f,350,.4f,.6f,-60,-2,.3f,.7f,0}},
 {"Lucy Bedroque", {.9f,9,.15f,.55f,.45f,12,130,20000,3,2,.6f,.22f,360,.4f,.7f,-60,-1,.4f,.6f,0}},
 {"Bleood", {1,2,.35f,.65f,.55f,8,100,9000,2,1,.4f,.28f,420,.5f,.85f,-60,-1,.25f,.6f,.1f}},
 {"xaviersobased", {.9f,3,.55f,.7f,.3f,4,200,11000,2,4,.45f,.16f,260,.3f,.45f,-55,-2,.1f,.4f,.35f}},
 {"2hollis", {1,10,.3f,.8f,.45f,0,150,20000,4,3,.6f,.22f,330,.4f,.7f,-58,-3,.55f,.7f,0}},
 {"Autumn!", {.95f,6,.2f,.6f,.45f,15,110,17000,3,2,.5f,.25f,400,.4f,.7f,-60,-2,.35f,.7f,0}},
 {"Glokk40Spaz", {.8f,3,.7f,.85f,.1f,8,130,13000,3,4,.55f,.1f,180,.2f,.25f,-52,-4,.1f,.4f,.08f}},
 {"Basement Tape", {.6f,0,.45f,.6f,.3f,30,160,7500,2,2,.4f,.15f,280,.35f,.5f,-55,-2,.2f,.3f,.3f}},
 {"Neon Static", {1,8,.75f,.8f,.35f,0,220,16000,5,5,.6f,.3f,250,.55f,.55f,-52,-5,.5f,.7f,.45f}},
 {"Ghost Double", {1,6,.15f,.6f,.6f,10,150,15000,3,2,.5f,.3f,500,.5f,.9f,-60,-3,.85f,.8f,0}},
 {"Broken Radio", {.8f,0,.65f,.75f,.08f,10,450,3200,0,6,.2f,.1f,200,.2f,.3f,-55,-3,0,.3f,.4f}},
 {"Clean Start", {.5f,3,.05f,.4f,.15f,40,90,20000,3,2,.4f,.08f,250,.2f,.4f,-60,0,0,.5f,0}}};
constexpr int ARTISTS = 14;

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
    l.add(std::make_unique<AudioParameterBool>(ParameterID{"bypass",1}, "Bypass", false));
    return l;
  }
  void load(int i) {
    state.state.setProperty("preset", presets[i].name, nullptr);
    for (int k = 0; k < N; ++k) { auto* p = state.getParameter(defs[k].id); p->setValueNotifyingHost(p->convertTo0to1(presets[i].v[k])); }
  }
  float get(const char* id) const { return state.getRawParameterValue(id)->load(); }

  void prepareToPlay(double s, int) override {
    sr = (float) s; win = winT = sr * .03f; dbuf.assign(8192, 0); dw = 0; lfo = 0; held = 0; hold = 0;
    ring.assign(8192, 0); hist.assign(2048, 0); echo.assign(size_t(sr), 0);
    for (auto& f : eq) { *f.coefficients = dsp::IIR::ArrayCoefficients<float>::makeAllPass(sr, 1000); f.reset(); }
    reverb.setSampleRate(s); reverb.reset();
    w = h = e = count = 0; phase = 0; ratio = target = 1; level = .02f; env = gateGain = sEnv = lp = 0;
    setLatencySamples(int(win / 2));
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
    if (get("bypass") > .5f) return;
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
      if (++count >= 512) { count = 0; float hz = detect(); target = hz > 0 ? std::pow(snap(hz), tune) : 1.f;
        if (hz > 0) { float P = sr/hz; winT = 2*P*jmax(1, roundToInt(sr*.015f/P)); } }  // window locked to your pitch = less warble
      win += jlimit(-.02f, .02f, winT - win);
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
      const float crush = get("crush");
      if (--hold <= 0) { hold = 1 + int(crush*5); float q = std::pow(2.f, 12 - crush*7); held = std::round(x*q)/q; }
      if (crush > 0) x += (held - x) * jmin(1.f, crush*2);

      float d = echo[size_t((e - dLen + (int) echo.size()) % (int) echo.size())];
      echo[size_t(e)] = x + d*fb; e = (e+1) % (int) echo.size();
      float wet = d*dMix*(1 - get("duck")*jmin(1.f, env*8));
      dbuf[size_t(dw)] = x; lfo += 6.2832f*.6f/sr; if (lfo > 6.2832f) lfo -= 6.2832f;
      auto dread = [this](float ms) { float p = dw - ms*.001f*sr; while (p < 0) p += 8192; int i = (int) p; float f = p - i; return dbuf[size_t(i&8191)]*(1-f) + dbuf[size_t((i+1)&8191)]*f; };
      const float dm = get("dbl")*.6f;
      L[s] = x + wet + dm*dread(14 + 3*std::sin(lfo)); R[s] = x + wet + dm*dread(23 + 3*std::cos(lfo));
      dw = (dw+1) & 8191;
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
  std::vector<float> ring, hist, echo, dbuf;
  float win = 1323, winT = 1323, lfo = 0, held = 0; int hold = 0, dw = 0;
  dsp::IIR::Filter<float> eq[5];
  Reverb reverb;
  float sr = 44100, phase = 0, ratio = 1, target = 1, level = .02f, env = 0, gateGain = 0, sEnv = 0, lp = 0;
  int w = 0, h = 0, e = 0, count = 0;
};

static const Colour bg(0xff0c0814), panel(0xff171022), pink(0xffff2bd6), cyan(0xff27f5ff), lime(0xffb6ff3b), violet(0xff9b5cff), txt(0xffd9d2e8);
struct Look : LookAndFeel_V4 {
  Look() {
    setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack); setColour(Slider::textBoxTextColourId, txt);
    setColour(ComboBox::backgroundColourId, panel); setColour(ComboBox::outlineColourId, violet);
    setColour(PopupMenu::backgroundColourId, panel); setColour(PopupMenu::highlightedBackgroundColourId, violet);
    setColour(TextButton::buttonColourId, panel); setColour(TextButton::buttonOnColourId, pink);
    setColour(TextButton::textColourOnId, bg); setColour(TextButton::textColourOffId, txt);
  }
  // segmented LED ring that lights up as you turn
  void drawRotarySlider(Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider& s) override {
    auto r = Rectangle<int>(x,y,w,h).toFloat(); float rad = jmin(r.getWidth(), r.getHeight())*.5f - 3;
    auto c = r.getCentre(); float a = a0 + pos*(a1-a0); auto col = s.findColour(Slider::rotarySliderFillColourId);
    const int segs = 21;
    for (int i = 0; i < segs; ++i) {
      float t = i/float(segs-1), an = a0 + t*(a1-a0); bool lit = t <= pos && pos > 0;
      Line<float> l(c.getPointOnCircumference(rad*.76f, an), c.getPointOnCircumference(rad, an));
      if (lit) { g.setColour(col.withAlpha(.25f)); g.drawLine(l, 6); }
      g.setColour(lit ? col : Colour(0xff342a44)); g.drawLine(l, 2.5f);
    }
    auto cap = Rectangle<float>(rad*1.3f, rad*1.3f).withCentre(c);
    g.setGradientFill(ColourGradient(Colour(0xff4a4356), cap.getTopLeft(), Colour(0xff0a070f), cap.getBottomRight(), false)); g.fillEllipse(cap);
    g.setColour(col); g.drawLine({c.getPointOnCircumference(rad*.2f,a), c.getPointOnCircumference(rad*.6f,a)}, 3);
  }
};

class Editor : public AudioProcessorEditor, private Timer {
public:
  Editor(Vox& v) : AudioProcessorEditor(v), vox(v) {
    setLookAndFeel(&look);
    const Colour cols[] = {cyan, violet, lime, pink};
    for (int i = 0; i < N; ++i) {
      auto& s = knobs[i]; s.setSliderStyle(Slider::RotaryVerticalDrag);
      s.setTextBoxStyle(Slider::TextBoxBelow, false, 64, 14); addAndMakeVisible(s);
      s.setVelocityModeParameters(.5, 1, 0, true, ModifierKeys::shiftModifier);  // hold Shift = fine control
      s.setPopupDisplayEnabled(true, false, this);
      att[i] = std::make_unique<AudioProcessorValueTreeState::SliderAttachment>(vox.state, defs[i].id, s);
      s.setNumDecimalPlacesToDisplay(defs[i].hi <= 1 ? 2 : 0); s.updateText();
      s.setColour(Slider::rotarySliderFillColourId, i < 5 ? pink : cyan);
    }
    for (int m = 0; m < 4; ++m) for (int k : groups[m]) if (k >= 0) knobs[k].setColour(Slider::rotarySliderFillColourId, cols[m]);
    preset.addSectionHeading("Artist types");
    for (int i = 0; i < NP; ++i) { if (i == ARTISTS) preset.addSectionHeading("Originals"); preset.addItem(presets[i].name, i+1); }
    preset.setTextWhenNothingSelected("Pick a preset");
    for (int i = 0; i < NP; ++i) if (vox.state.state["preset"].toString() == presets[i].name) { preset.setSelectedId(i+1, dontSendNotification); defaults(i); }
    preset.onChange = [this] { int i = preset.getSelectedId()-1; if (i >= 0) { vox.load(i); defaults(i); } };
    prev.onClick = [this] { step(-1); }; next.onClick = [this] { step(1); };
    key.addItemList({"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"}, 1);
    scale.addItemList({"Chromatic","Major","Minor"}, 1);
    ka = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment>(vox.state, "key", key);
    sa = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment>(vox.state, "scale", scale);
    autoBtn.setClickingTogglesState(true); bypass.setClickingTogglesState(true);
    aa = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment>(vox.state, "auto", autoBtn);
    ba = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment>(vox.state, "bypass", bypass);
    other = vox.state.copyState();
    ab.onClick = [this] { auto now = vox.state.copyState(); vox.state.replaceState(other); other = now; isB = !isB; ab.setButtonText(isB ? "B" : "A"); };
    save.onClick = [this] { choose(true); }; open.onClick = [this] { choose(false); };
    for (Component* c : std::initializer_list<Component*>{&preset,&prev,&next,&key,&scale,&autoBtn,&bypass,&ab,&save,&open}) addAndMakeVisible(c);
    setSize(1000, 640); startTimerHz(30);
  }
  ~Editor() override { setLookAndFeel(nullptr); }
  void defaults(int i) { for (int k = 0; k < N; ++k) knobs[k].setDoubleClickReturnValue(true, presets[i].v[k]); }
  void step(int d) { int i = preset.getSelectedId()-1; preset.setSelectedId(i < 0 ? 1 : (i+d+NP)%NP + 1); }
  void choose(bool saving) {
    chooser = std::make_unique<FileChooser>(saving ? "Save preset" : "Open preset", File::getSpecialLocation(File::userDocumentsDirectory), "*.ugvox");
    int flags = saving ? FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting : FileBrowserComponent::openMode;
    chooser->launchAsync(flags | FileBrowserComponent::canSelectFiles, [this, saving](const FileChooser& fc) {
      auto f = fc.getResult(); if (f == File()) return;
      if (saving) { if (auto x = vox.state.copyState().createXml()) x->writeTo(f.withFileExtension("ugvox")); }
      else if (auto x = parseXML(f)) vox.state.replaceState(ValueTree::fromXml(*x));
    });
  }
  void timerCallback() override { shown = jmax(vox.meter.load(), shown*.85f); repaint(20, 60, 960, 130); }
  void box(Graphics& g, Rectangle<float> r, const String& title, Colour c) {
    g.setColour(panel.withAlpha(.92f)); g.fillRoundedRectangle(r, 4);
    g.setColour(c.withAlpha(.2f)); g.drawRoundedRectangle(r, 4, 5);
    g.setColour(c); g.drawRoundedRectangle(r, 4, 1.2f);
    g.setFont(FontOptions(14, Font::bold)); g.drawText(title, r.removeFromTop(24).reduced(10, 0), Justification::centredLeft);
  }
  void paint(Graphics& g) override {
    g.fillAll(bg);
    Random rn(7);  // fixed seed: grain and scratches stay put
    for (int i = 0; i < 2600; ++i) { g.setColour(Colours::white.withAlpha(rn.nextFloat()*.09f)); g.fillRect(rn.nextInt(1000), rn.nextInt(640), 1 + rn.nextInt(2), 1); }
    g.setFont(FontOptions("Impact", 36, Font::plain));
    g.setColour(cyan); g.drawText("UG VOX", 18, 10, 160, 40, Justification::left);
    g.setColour(pink); g.drawText("UG VOX", 22, 12, 160, 40, Justification::left);
    box(g, {20, 60, 960, 130}, {}, violet);
    float t = (float) Time::getMillisecondCounterHiRes()*.008f, lv = jmin(1.f, shown*2);
    Random jit((int) t);
    for (int x = 180; x < 960; x += 7) {
      float hgt = 3 + lv*90*std::abs(std::sin(x*.043f + t))*(.4f + .6f*jit.nextFloat());
      g.setColour(pink.interpolatedWith(cyan, (x-180)/780.f)); g.fillRect((float) x, 125 - hgt*.5f, 4.f, hgt);
    }
    g.setColour(pink); g.drawRect(52.f, 82.f, 86.f, 86.f, 3.f);
    g.setColour(cyan); g.fillRect(66.f, 104.f, 20.f, 5.f); g.fillRect(104.f, 104.f, 20.f, 5.f);
    g.setColour(lime); float mo = 4 + lv*30; g.fillRect(72.f, 140 - mo*.5f, 46.f, mo);
    box(g, {20, 198, 960, 160}, "Main", pink);
    const char* titles[] = {"Tone", "Echo and room", "Clean up", "Character"}; const Colour cols[] = {cyan, violet, lime, pink};
    for (int i = 0; i < 4; ++i) box(g, {20.f + i*242, 366, 234, 260}, titles[i], cols[i]);
    g.setColour(txt); g.setFont(FontOptions(12, Font::bold));
    for (int i = 0; i < N; ++i) g.drawText(defs[i].name, knobs[i].getX(), knobs[i].getY()-14, knobs[i].getWidth(), 13, Justification::centred);
  }
  void resized() override {
    prev.setBounds(180,16,28,28); preset.setBounds(212,16,210,28); next.setBounds(426,16,28,28);
    key.setBounds(466,16,58,28); scale.setBounds(528,16,100,28); autoBtn.setBounds(636,16,84,28); ab.setBounds(726,16,36,28);
    bypass.setBounds(768,16,70,28); save.setBounds(844,16,64,28); open.setBounds(914,16,66,28);
    for (int i = 0; i < 5; ++i) knobs[i].setBounds(40 + i*188, 236, 168, 116);
    for (int m = 0; m < 4; ++m) for (int k = 0; k < 4; ++k) if (groups[m][k] >= 0)
      knobs[groups[m][k]].setBounds(26 + m*242 + (k%2)*112, 408 + (k/2)*108, 108, 92);
  }
private:
  static constexpr int NP = (int) std::size(presets);
  const int groups[4][4] = {{6,8,9,7}, {11,12,13,14}, {5,15,10,16}, {17,18,19,-1}};
  Vox& vox; Look look; Slider knobs[N]; ComboBox preset, key, scale; float shown = 0; bool isB = false; ValueTree other;
  TextButton prev{"<"}, next{">"}, autoBtn{"Auto level"}, bypass{"Bypass"}, ab{"A"}, save{"Save"}, open{"Open"};
  std::unique_ptr<FileChooser> chooser;
  std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> att[N];
  std::unique_ptr<AudioProcessorValueTreeState::ComboBoxAttachment> ka, sa;
  std::unique_ptr<AudioProcessorValueTreeState::ButtonAttachment> aa, ba;
};
AudioProcessorEditor* Vox::createEditor() { return new Editor(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Vox(); }
