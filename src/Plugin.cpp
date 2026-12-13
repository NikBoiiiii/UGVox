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
  std::atomic<float> meter {0}, inMeter {0};
  std::atomic<int> note {-1};
  Vox() : AudioProcessor(BusesProperties().withInput("In", AudioChannelSet::stereo()).withOutput("Out", AudioChannelSet::stereo())),
          state(*this, nullptr, "UGVOX", layout()) { load(0); }
  static AudioProcessorValueTreeState::ParameterLayout layout() {
    AudioProcessorValueTreeState::ParameterLayout l;
    for (auto& d : defs) l.add(std::make_unique<AudioParameterFloat>(ParameterID{d.id,1}, d.name, NormalisableRange<float>(d.lo,d.hi), d.lo));
    l.add(std::make_unique<AudioParameterChoice>(ParameterID{"key",1}, "Key", StringArray{"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"}, 0));
    l.add(std::make_unique<AudioParameterChoice>(ParameterID{"scale",1}, "Scale", StringArray{"Chromatic","Major","Minor"}, 0));
    l.add(std::make_unique<AudioParameterBool>(ParameterID{"auto",1}, "Auto level", true));
    l.add(std::make_unique<AudioParameterBool>(ParameterID{"bypass",1}, "Bypass", false));
    l.add(std::make_unique<AudioParameterFloat>(ParameterID{"amount",1}, "Amount", NormalisableRange<float>(0, 1.5f), 1.f));
    l.add(std::make_unique<AudioParameterChoice>(ParameterID{"sync",1}, "Echo sync", StringArray{"Free","1/4","1/8 dotted","1/8","1/16"}, 0));
    l.add(std::make_unique<AudioParameterBool>(ParameterID{"throw",1}, "Throw", false));
    for (auto id : {"onTune","onTone","onFx","onChar"}) l.add(std::make_unique<AudioParameterBool>(ParameterID{id,1}, id, true));
    return l;
  }
  void load(int i) {
    state.state.setProperty("preset", presets[i].name, nullptr);
    for (auto id : {"onTune","onTone","onFx","onChar"}) state.getParameter(id)->setValueNotifyingHost(1);
    for (int k = 0; k < N; ++k) { auto* p = state.getParameter(defs[k].id); p->setValueNotifyingHost(p->convertTo0to1(presets[i].v[k])); }
  }
  float get(const char* id) const { return state.getRawParameterValue(id)->load(); }

  void prepareToPlay(double s, int) override {
    sr = (float) s; maxP = int(sr/80); lat = int(maxP*2.5f) + 8;
    ola.assign(8192, 0); thrown.assign(size_t(sr*4), 0); te = 0; tg = 0;
    now = 16384; nextSyn = double(now - lat); mark = now - lat; period = sr*.005f; dbuf.assign(8192, 0); dw = 0; lfo = 0; held = 0; hold = 0;
    ring.assign(8192, 0); hist.assign(2048, 0); echo.assign(size_t(sr*4), 0);
    for (auto& f : eq) { *f.coefficients = dsp::IIR::ArrayCoefficients<float>::makeAllPass(sr, 1000); f.reset(); }
    reverb.setSampleRate(s); reverb.reset();
    h = e = count = 0; ratio = target = 1; level = .02f; env = gateGain = sEnv = lp = 0;
    setLatencySamples(lat);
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
  // one output sample: copy whole pitch cycles and re-space them at the corrected pitch
  float shift() {
    const int64 o = now - lat;
    auto in = [this](int64 i) { return ring[size_t(i & 8191)]; };
    while (nextSyn <= double(o) + period) {
      const int P = jmax(16, roundToInt(period));
      if (std::abs(double(mark) - nextSyn) > 4*P) mark = int64(nextSyn);
      while (double(mark) + P*.5 < nextSyn) {
        int best = 0; float top = -1e9f;
        for (int d = -P/8; d <= P/8; ++d) { float c = 0; for (int k = -P/2; k < P/2; k += 3) c += in(mark+k)*in(mark+P+d+k); if (c > top) { top = c; best = d; } }
        mark += P + best;
      }
      const int64 centre = int64(nextSyn);
      for (int k = -P; k < P; ++k) if (centre + k >= o)
        ola[size_t((centre+k) & 8191)] += in(mark+k) * (.5f + .5f*std::cos(MathConstants<float>::pi*k/P)) / ratio;
      nextSyn += P / ratio;
    }
    const float y = ola[size_t(o & 8191)]; ola[size_t(o & 8191)] = 0; ++now;
    return y;
  }

  void processBlock(AudioBuffer<float>& buf, MidiBuffer&) override {
    ScopedNoDenormals nd;
    if (get("bypass") > .5f) return;
    inMeter.store(buf.getMagnitude(0, buf.getNumSamples()));
    const bool onTune = get("onTune") > .5f, onTone = get("onTone") > .5f, onFx = get("onFx") > .5f, onChar = get("onChar") > .5f;
    const int n = buf.getNumSamples();
    auto* L = buf.getWritePointer(0); auto* R = buf.getWritePointer(1);
    using C = dsp::IIR::ArrayCoefficients<float>;
    *eq[0].coefficients = C::makeHighPass(sr, get("lowcut"));
    *eq[1].coefficients = C::makePeakFilter(sr, 350, .9f, Decibels::decibelsToGain(-get("mud")));
    *eq[2].coefficients = C::makePeakFilter(sr, 3500, .8f, Decibels::decibelsToGain(get("presence")));
    *eq[3].coefficients = C::makeHighShelf(sr, 9000, .7f, Decibels::decibelsToGain(get("air")*get("amount")));
    *eq[4].coefficients = C::makeLowPass(sr, jmin(get("highcut"), sr*.45f));
    const float amt = get("amount");
    const float tune = onTune ? get("tune") : 0.f, punch = jmin(1.f, get("punch")*amt), grit = onChar ? jmin(1.f, get("grit")*amt) : 0.f, dess = get("deess");
    const float glide = 1 - std::exp(-1.f / (sr * (get("speed")*.001f + .001f)));
    const float thr = -12 - 24*punch, ratioC = 2 + 6*punch, gateT = Decibels::decibelsToGain(get("gate"));
    const float atk = std::exp(-1/(sr*.003f)), rel = std::exp(-1/(sr*.09f));
    const float drive = 1 + 14*grit, out = Decibels::decibelsToGain(get("output"));
    const float dMix = onFx ? get("delay")*amt : 0.f, fb = get("feedback");
    double bpm = 120;
    if (auto* ph = getPlayHead()) if (auto pos = ph->getPosition()) if (auto b = pos->getBpm()) bpm = *b;
    const float beats[] = {0, 1, .75f, .5f, .25f}; const int sync = (int) get("sync");
    const float secs = sync > 0 ? float(60/bpm)*beats[sync] : get("time")*.001f;
    const int dLen = jlimit(1, (int) echo.size()-1, int(secs*sr));
    const bool throwing = get("throw") > .5f;
    const bool autoLv = get("auto") > .5f;

    for (int s = 0; s < n; ++s) {
      float x = .5f*(L[s]+R[s]);
      // auto level toward about -18 dB, frozen during silence
      if (std::abs(x) > gateT) level += (x*x - level) / (sr*.5f);
      if (autoLv) x *= jlimit(.25f, 8.f, .125f / (std::sqrt(level) + 1e-6f));
      gateGain += ((std::abs(.5f*(L[s]+R[s])) > gateT ? 1.f : 0.f) - gateGain) * .002f;
      x *= jmin(1.f, gateGain*3);

      ring[size_t(now & 8191)] = x; hist[size_t(h)] = x; h = (h+1) & 2047;
      if (++count >= 256) { count = 0; float hz = detect();
        note.store(hz > 0 ? roundToInt(69 + 12*std::log2(snap(hz)*hz/440.f)) : -1);
        period = hz > 0 ? jmin(sr/hz, (float) maxP) : sr*.005f;
        target = hz > 0 ? std::pow(snap(hz), tune) : 1.f; if (hz <= 0) ratio = 1; }
      ratio += (target - ratio) * glide;
      x = shift();
      for (int k = 0; k < (onTone ? 3 : 1); ++k) x = eq[k].processSample(x);
      float a = std::abs(x); env = a > env ? atk*env + (1-atk)*a : rel*env + (1-rel)*a;
      float over = Decibels::gainToDecibels(env) - thr;
      if (over > 0) x *= Decibels::decibelsToGain(-over*(1 - 1/ratioC));
      x *= Decibels::decibelsToGain(-thr*.4f);
      if (onTone) x = eq[3].processSample(x);
      lp += (x - lp) * jmin(1.f, 6.2832f*6000/sr); float hf = x - lp;
      sEnv = jmax(std::abs(hf), sEnv*rel);
      if (sEnv > .1f) x -= hf * dess * (1 - .1f/sEnv);
      if (grit > 0) x += grit * (std::tanh(drive*x)/std::sqrt(drive) - x);
      if (onTone) x = eq[4].processSample(x);
      const float crush = onChar ? jmin(1.f, get("crush")*amt) : 0.f;
      if (--hold <= 0) { hold = 1 + int(crush*5); float q = std::pow(2.f, 12 - crush*7); held = std::round(x*q)/q; }
      if (crush > 0) x += (held - x) * jmin(1.f, crush*2);

      float d = echo[size_t((e - dLen + (int) echo.size()) % (int) echo.size())];
      echo[size_t(e)] = x + d*fb; e = (e+1) % (int) echo.size();
      float wet = d*dMix*(1 - get("duck")*jmin(1.f, env*8));
      tg += ((throwing ? 1.f : 0.f) - tg) * .003f;
      const float t = thrown[size_t((te - dLen + (int) thrown.size()) % (int) thrown.size())];
      thrown[size_t(te)] = x*tg + t*.55f; te = (te+1) % (int) thrown.size(); wet += t*.6f;
      dbuf[size_t(dw)] = x; lfo += 6.2832f*.6f/sr; if (lfo > 6.2832f) lfo -= 6.2832f;
      auto dread = [this](float ms) { float p = dw - ms*.001f*sr; while (p < 0) p += 8192; int i = (int) p; float f = p - i; return dbuf[size_t(i&8191)]*(1-f) + dbuf[size_t((i+1)&8191)]*f; };
      const float dm = onFx ? jmin(1.f, get("dbl")*amt)*.6f : 0.f;
      L[s] = x + wet + dm*dread(14 + 3*std::sin(lfo)); R[s] = x + wet + dm*dread(23 + 3*std::cos(lfo));
      dw = (dw+1) & 8191;
    }
    meter.store(buf.getMagnitude(0, n));
    Reverb::Parameters rp; const float sp = onFx ? jmin(1.f, get("space")*get("amount")) : 0.f;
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
  std::vector<float> ring, hist, echo, dbuf, ola, thrown;
  int64 now = 0, mark = 0; double nextSyn = 0; float period = 240, tg = 0; int maxP = 600, lat = 1508, te = 0;
  float lfo = 0, held = 0; int hold = 0, dw = 0;
  dsp::IIR::Filter<float> eq[5];
  Reverb reverb;
  float sr = 44100, ratio = 1, target = 1, level = .02f, env = 0, gateGain = 0, sEnv = 0, lp = 0;
  int h = 0, e = 0, count = 0;
};

static const Colour bg(0xff121214), steel(0xff1d1d21), edge(0xff34343a), bone(0xffe8e3d8), dim(0xff85817a), blood(0xffd7263d);
struct Look : LookAndFeel_V4 {
  Look() {
    setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack); setColour(Slider::textBoxTextColourId, dim);
    setColour(ComboBox::backgroundColourId, bg); setColour(ComboBox::outlineColourId, edge); setColour(ComboBox::textColourId, bone);
    setColour(PopupMenu::backgroundColourId, steel); setColour(PopupMenu::highlightedBackgroundColourId, blood);
    setColour(TextButton::buttonColourId, bg); setColour(TextButton::buttonOnColourId, blood);
    setColour(TextButton::textColourOnId, bone); setColour(TextButton::textColourOffId, bone);
  }
  // machined black knob: knurled edge, thin red travel arc, bone pointer
  void drawRotarySlider(Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider&) override {
    auto r = Rectangle<int>(x,y,w,h).toFloat(); float rad = jmin(r.getWidth(), r.getHeight())*.5f - 2;
    auto c = r.getCentre(); float a = a0 + pos*(a1-a0);
    Path back, arc; back.addCentredArc(c.x,c.y,rad,rad,0,a0,a1,true); arc.addCentredArc(c.x,c.y,rad,rad,0,a0,a,true);
    g.setColour(Colour(0xff08080a)); g.strokePath(back, PathStrokeType(3)); g.setColour(blood); g.strokePath(arc, PathStrokeType(3));
    float k = rad - 6; auto cap = Rectangle<float>(k*2, k*2).withCentre(c);
    g.setColour(Colours::black.withAlpha(.5f)); g.fillEllipse(cap.translated(0, 4));
    g.setGradientFill(ColourGradient(Colour(0xff3d3d44), c.x, cap.getY(), Colour(0xff0e0e10), c.x, cap.getBottom(), false)); g.fillEllipse(cap);
    g.setColour(Colour(0xff55555d));
    for (int i = 0; i < 36; ++i) { float an = a + i*MathConstants<float>::twoPi/36; g.drawLine({c.getPointOnCircumference(k*.86f,an), c.getPointOnCircumference(k*.97f,an)}, 1); }
    g.setColour(Colour(0xff1a1a1e)); g.fillEllipse(cap.reduced(k*.22f));
    g.setColour(bone); g.drawLine({c.getPointOnCircumference(k*.3f,a), c.getPointOnCircumference(k*.74f,a)}, 2.5f);
  }
};

class Editor : public AudioProcessorEditor, private Timer {
public:
  Editor(Vox& v) : AudioProcessorEditor(v), vox(v) {
    setLookAndFeel(&look);
        for (int i = 0; i < N; ++i) {
      auto& s = knobs[i]; s.setSliderStyle(Slider::RotaryVerticalDrag);
      s.setTextBoxStyle(Slider::TextBoxBelow, false, 64, 14); addAndMakeVisible(s);
      s.setVelocityModeParameters(.5, 1, 0, true, ModifierKeys::shiftModifier);  // hold Shift = fine control
      s.setPopupDisplayEnabled(true, false, this);
      att[i] = std::make_unique<AudioProcessorValueTreeState::SliderAttachment>(vox.state, defs[i].id, s);
      s.setNumDecimalPlacesToDisplay(defs[i].hi <= 1 ? 2 : 0); s.updateText();
    }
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
    const char* ids[] = {"onTone","onFx","onTune","onChar"};
    for (int i = 0; i < 4; ++i) {
      power[i].setClickingTogglesState(true); addAndMakeVisible(power[i]);
      pa[i] = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment>(vox.state, ids[i], power[i]);
    }
    amount.setSliderStyle(Slider::RotaryVerticalDrag); amount.setTextBoxStyle(Slider::TextBoxBelow, false, 64, 14);
    addAndMakeVisible(amount); amtA = std::make_unique<AudioProcessorValueTreeState::SliderAttachment>(vox.state, "amount", amount);
    amount.setDoubleClickReturnValue(true, 1); amount.setNumDecimalPlacesToDisplay(2); amount.updateText();
    sync.addItemList({"Echo free","1/4","1/8 dotted","1/8","1/16"}, 1); addAndMakeVisible(sync);
    syncA = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment>(vox.state, "sync", sync);
    throwBtn.onStateChange = [this] { auto* p = vox.state.getParameter("throw"); float v = throwBtn.isDown() ? 1.f : 0.f; if (p->getValue() != v) p->setValueNotifyingHost(v); };
    addAndMakeVisible(throwBtn);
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
  void timerCallback() override {
    for (auto& b : power) b.setButtonText(b.getToggleState() ? "On" : "Off");
    hist[head] = jmin(1.f, vox.meter.load()*1.6f); head = (head+1) % 120;
    in = jmax(vox.inMeter.load(), in*.85f); shown = jmax(vox.meter.load(), shown*.85f);
    repaint(20, 64, 960, 164);
  }
  void plate(Graphics& g, Rectangle<float> r, const String& title) {
    g.setGradientFill(ColourGradient(steel.brighter(.06f), 0, r.getY(), steel.darker(.15f), 0, r.getBottom(), false));
    g.fillRoundedRectangle(r, 6); g.setColour(edge); g.drawRoundedRectangle(r, 6, 1);
    for (auto p : {r.getBottomLeft().translated(10,-10), r.getBottomRight().translated(-10,-10)}) {
      g.setColour(Colour(0xff09090a)); g.fillEllipse(p.x-3.5f, p.y-3.5f, 7, 7); g.setColour(edge); g.drawLine(p.x-2.5f, p.y+1.5f, p.x+2.5f, p.y-1.5f, 1);
    }
    g.setColour(bone); g.setFont(FontOptions(15, Font::bold)); g.drawText(title, r.removeFromTop(32).reduced(14, 0), Justification::centredLeft);
  }
  void paint(Graphics& g) override {
    g.fillAll(bg);
    g.setColour(bone); g.setFont(FontOptions("Arial Black", 24, Font::plain)); g.drawText("UG VOX", 20, 14, 140, 32, Justification::left);
    g.setColour(blood); g.fillRect(20, 48, 960, 2);
    // screen: live note, scrolling level history, in and out meters
    g.setColour(Colour(0xff070708)); g.fillRoundedRectangle(20, 64, 960, 164, 8);
    static const char* names[] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
    int n = vox.note.load(); bool sing = n >= 0 && shown > .01f;
    g.setColour(sing ? bone : edge); g.setFont(FontOptions("Arial Black", 76, Font::plain));
    g.drawText(sing ? String(names[n % 12]) : String("--"), 36, 84, 170, 96, Justification::centred);
    g.setColour(dim); g.setFont(FontOptions(13)); g.drawText(preset.getSelectedId() > 0 ? preset.getText() : String("No preset"), 36, 190, 170, 20, Justification::centred);
    for (int i = 0; i < 120; ++i) {
      float v = hist[(head+i) % 120], h = 2 + v*100;
      g.setColour(blood.withAlpha(.25f + .75f*i/119.f)); g.fillRect(226 + i*5.6f, 146 - h*.5f, 3.f, h);
    }
    const float lv[] = {in, shown}; const char* tag[] = {"In", "Out"};
    for (int m = 0; m < 2; ++m) {
      float x = 918 + m*28.f, db = jlimit(0.f, 1.f, (Decibels::gainToDecibels(lv[m]) + 48)/48);
      for (int i = 0; i < 20; ++i) { g.setColour(i < db*20 ? (i > 16 ? blood : bone) : steel); g.fillRect(x, 194 - i*6.f, 16.f, 4.f); }
      g.setColour(dim); g.drawText(tag[m], (int) x - 6, 204, 28, 16, Justification::centred);
    }
    plate(g, {20, 240, 960, 152}, {});
    const char* titles[] = {"Tone", "Echo and room", "Clean up", "Character"};
    for (int i = 0; i < 4; ++i) plate(g, {20.f + i*242, 402, 234, 228}, titles[i]);
    g.setFont(FontOptions(12, Font::bold));
    g.setColour(bone); g.drawText("Amount", amount.getX(), amount.getY()-15, amount.getWidth(), 14, Justification::centred);
    for (int i = 0; i < N; ++i) { g.setColour(i < 5 ? bone : dim); g.drawText(defs[i].name, knobs[i].getX(), knobs[i].getY()-15, knobs[i].getWidth(), 14, Justification::centred); }
  }
  void resized() override {
    prev.setBounds(180,16,28,28); preset.setBounds(212,16,210,28); next.setBounds(426,16,28,28);
    key.setBounds(466,16,58,28); scale.setBounds(528,16,100,28); autoBtn.setBounds(636,16,84,28); ab.setBounds(726,16,36,28);
    bypass.setBounds(768,16,70,28); save.setBounds(844,16,64,28); open.setBounds(914,16,66,28);
    for (int i = 0; i < 5; ++i) knobs[i].setBounds(188 + i*158, 264, 150, 118);
    amount.setBounds(30, 264, 150, 118); sync.setBounds(690,70,110,22); throwBtn.setBounds(806,70,92,22);
    power[0].setBounds(208,408,40,20); power[1].setBounds(450,408,40,20); power[2].setBounds(298,248,36,18); power[3].setBounds(934,408,40,20);
    for (int m = 0; m < 4; ++m) for (int k = 0; k < 4; ++k) if (groups[m][k] >= 0)
      knobs[groups[m][k]].setBounds(26 + m*242 + (k%2)*112, 452 + (k/2)*86, 108, 70);
  }
private:
  static constexpr int NP = (int) std::size(presets);
  const int groups[4][4] = {{6,8,9,7}, {11,12,13,14}, {5,15,10,16}, {17,18,19,-1}};
  Vox& vox; Look look; Slider knobs[N]; ComboBox preset, key, scale; Slider amount; ComboBox sync; TextButton throwBtn{"Throw"}; std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> amtA; std::unique_ptr<AudioProcessorValueTreeState::ComboBoxAttachment> syncA; float shown = 0, in = 0, hist[120] {}; int head = 0; TextButton power[4]; std::unique_ptr<AudioProcessorValueTreeState::ButtonAttachment> pa[4]; bool isB = false; ValueTree other;
  TextButton prev{"<"}, next{">"}, autoBtn{"Auto level"}, bypass{"Bypass"}, ab{"A"}, save{"Save"}, open{"Open"};
  std::unique_ptr<FileChooser> chooser;
  std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> att[N];
  std::unique_ptr<AudioProcessorValueTreeState::ComboBoxAttachment> ka, sa;
  std::unique_ptr<AudioProcessorValueTreeState::ButtonAttachment> aa, ba;
};
AudioProcessorEditor* Vox::createEditor() { return new Editor(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Vox(); }
