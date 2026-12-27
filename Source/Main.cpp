#include <JuceHeader.h>
using namespace juce;
constexpr int NP=18, NPRE=20;
struct Def { const char* name; float lo,hi,def; };
static const Def D[NP]={{"INPUT dB",-12,12,0},{"LOW CUT Hz",10,60,25},{"BASS dB",-6,6,0},{"MUD CUT dB",0,6,1},{"PRESENCE dB",-5,5,0},{"AIR dB",-6,6,0},
{"DYN MUD %",0,100,30},{"DE-HARSH %",0,100,30},{"LOW COMP %",0,100,30},{"MID COMP %",0,100,20},{"HIGH COMP %",0,100,20},{"GLUE %",0,100,20},
{"SATURATE %",0,100,15},{"WIDTH %",50,160,100},{"MONO BASS Hz",20,200,110},{"CLIP %",0,100,10},{"LOUDNESS dB",0,14,5},{"CEILING dB",-3,-0.1f,-1}};
struct Pre { const char* name; float v[NP-2]; float loud; };
// in, cut, bass, mud, pres, air, dynMud, harsh, lo, mid, hi, glue, sat, width, mono, clip
static const Pre P[NPRE]={
{"Hi-Tech Standard",{0,28,1,1.5f,0.5f,1,35,35,35,25,25,25,20,108,120,15},6},
{"Clean Glass",{0,22,0,1,0,1.5f,20,25,15,10,15,10,5,105,100,0},4},
{"Crunch Reactor",{0,28,1,1,1.5f,0.5f,30,45,35,35,35,30,60,105,120,45},6},
{"Heavy Gravity",{0,26,3,2,0,0,45,30,55,30,20,40,30,102,130,25},6},
{"Boosted Club",{0,28,2.5f,1.5f,1.5f,2,30,35,45,30,30,30,25,112,120,25},8},
{"Dark Forest",{0,28,2,1,-1,-1,30,40,35,25,20,30,35,108,120,15},5},
{"Neuro Punch",{0,32,1,2,1,1,45,40,50,40,30,20,25,105,130,30},7},
{"Mud Remover",{0,32,-0.5f,4,0.5f,1,80,30,30,20,20,15,10,104,120,5},5},
{"Harsh Tamer",{0,25,0.5f,1,-1,0.5f,30,85,25,25,50,20,10,102,110,5},5},
{"Wide Cosmos",{0,28,0.5f,1.5f,0.5f,2,30,35,30,20,30,20,15,135,150,10},5},
{"Warm Tape",{0,22,1.5f,0.5f,-0.5f,-1,20,30,25,20,20,30,50,100,100,15},4},
{"Festival Loud",{0,30,1.5f,2,1,1.5f,45,45,55,45,40,40,35,108,130,55},9},
{"Dynamic Breathe",{0,22,0.5f,1,0,0.5f,25,25,10,5,5,10,8,105,100,0},2},
{"Kick And Bass Lock",{0,30,2,2.5f,0,0,50,25,70,20,15,25,20,100,160,20},6},
{"Acid Shine",{0,28,0.5f,1.5f,2,2.5f,35,55,30,30,35,25,30,112,120,20},6},
{"Vinyl Smooth",{0,30,1,1,-1,-1.5f,25,45,25,20,30,35,30,95,150,5},3},
{"Psy Full-On",{0,28,2,2,1,1,40,40,45,30,30,30,30,110,125,30},7},
{"Bright Morning",{0,28,0,2,1.5f,3.5f,35,50,25,25,30,20,15,115,120,10},5},
{"Sub Monster",{0,20,4.5f,2.5f,0,0.5f,45,30,60,20,20,25,25,103,140,20},5},
{"Red Line",{0,32,1,2,1.5f,1,50,55,60,55,50,50,55,108,140,75},11}};
struct Band { float env=0, gr=1;
  float gain(float level,float amt,float att,float rel) {
    env+=(level>env ? att : rel)*(level-env);
    float over=Decibels::gainToDecibels(env+1e-9f)-(-18.0f-amt*6);
    gr=over>0 ? Decibels::decibelsToGain(-over*amt*0.6f) : 1.0f;
    return gr*Decibels::decibelsToGain(amt*amt*2.5f); }
};
class Abyss : public AudioProcessor {
public:
  AudioProcessorValueTreeState state;
  std::atomic<float> lufs{-70}, grLim{0}, outPeak{0}; std::atomic<bool> bypass{false}, learning{false}, learned{false};
  float sum[3]={}; int count=0, preset=0;
  static AudioProcessorValueTreeState::ParameterLayout layout() {
    AudioProcessorValueTreeState::ParameterLayout l;
    for (int i=0;i<NP;++i) l.add(std::make_unique<AudioParameterFloat>(ParameterID{"p"+String(i),1},D[i].name,D[i].lo,D[i].hi,D[i].def));
    return l; }
  Abyss() : AudioProcessor(BusesProperties().withInput("In",AudioChannelSet::stereo(),true).withOutput("Out",AudioChannelSet::stereo(),true)), state(*this,nullptr,"S",layout()) {}
  float get(int i) { return *state.getRawParameterValue("p"+String(i)); }
  void set(int i,float v) { auto* q=state.getParameter("p"+String(i)); q->setValueNotifyingHost(q->convertTo0to1(v)); }
  void load(int n) { preset=(n+NPRE)%NPRE; for (int i=0;i<NP-2;++i) set(i,P[preset].v[i]); set(16,P[preset].loud); set(17,-1); }
  void startLearn() { learning=false; sum[0]=sum[1]=sum[2]=0; count=0; learning=true; }
  void applyLearn() {
    float total=(sum[0]+sum[1]+sum[2])/jmax(1,count); if (total<1e-6f) return;
    float lo=10*std::log10(sum[0]/count/total+1e-9f), hi=10*std::log10(sum[2]/count/total+1e-9f);
    set(0,jlimit(-12.0f,12.0f,-16-10*std::log10(total)));
    set(2,jlimit(-3.0f,3.0f,(-2.5f-lo)*0.6f)); set(5,jlimit(-3.0f,3.0f,(-14-hi)*0.35f));
    set(7,jlimit(15.0f,80.0f,35+(hi+14)*5));
  }
  void prepareToPlay(double s,int) override {
    sr=s; look=(int)(s*0.003); setLatencySamples(look-1);
    delay.setSize(2,look); delay.clear(); need.assign((size_t)look,1.0f); hold.assign((size_t)look,1.0f); pos=0; rel=1; hsum=(double)look; ms=0;
    dsp::ProcessSpec spec{s,512,2};
    for (auto* f:{&x1,&x2,&ap}) { f->prepare(spec); f->reset(); }
    x1.setCutoffFrequency(150); x2.setCutoffFrequency(3000); ap.setCutoffFrequency(3000); ap.setType(dsp::LinkwitzRileyFilterType::allpass);
    for (auto* f:{&mudBp,&harshBp,&sideHp}) { f->prepare(spec); f->reset(); }
    mudBp.setType(dsp::StateVariableTPTFilterType::bandpass); harshBp.setType(dsp::StateVariableTPTFilterType::bandpass); sideHp.setType(dsp::StateVariableTPTFilterType::highpass);
    mudBp.setCutoffFrequency(300); harshBp.setCutoffFrequency(3800); mudBp.setResonance(1); harshBp.setResonance(1);
    for (int c=0;c<2;++c) { for (auto& f:eq[c]) f.reset(); k1[c].reset(); k2[c].reset();
      k1[c].setCoefficients(IIRCoefficients::makeHighShelf(s,1681,0.707,1.585f)); k2[c].setCoefficients(IIRCoefficients::makeHighPass(s,38,0.5)); }
  }
  void releaseResources() override {}
  bool isBusesLayoutSupported(const BusesLayout& l) const override { return l.getMainInputChannelSet()==AudioChannelSet::stereo() && l.getMainOutputChannelSet()==AudioChannelSet::stereo(); }
  void processBlock(AudioBuffer<float>& b,MidiBuffer&) override {
    ScopedNoDenormals nd; float v[NP]; for (int i=0;i<NP;++i) v[i]=get(i);
    auto db=[](float d){ return Decibels::decibelsToGain(d); };
    for (int c=0;c<2;++c) {
      eq[c][0].setCoefficients(IIRCoefficients::makeHighPass(sr,v[1]));
      eq[c][1].setCoefficients(IIRCoefficients::makeLowShelf(sr,90,0.707,db(v[2])));
      eq[c][2].setCoefficients(IIRCoefficients::makePeakFilter(sr,280,1.0,db(-v[3])));
      eq[c][3].setCoefficients(IIRCoefficients::makePeakFilter(sr,3000,0.8,db(v[4])));
      eq[c][4].setCoefficients(IIRCoefficients::makeHighShelf(sr,10000,0.707,db(v[5]))); }
    sideHp.setCutoffFrequency(v[14]);
    float fast=1-std::exp(-1/(0.005f*(float)sr)), slow=1-std::exp(-1/(0.15f*(float)sr)), ceil=db(v[17]), inG=db(v[0]), pk=0, worst=1;
    bool by=bypass;
    for (int i=0;i<b.getNumSamples();++i) {
      float raw[2]={b.getSample(0,i),b.getSample(1,i)}, s[2], band[3][2], dryLow=0, dryMid=0, dryHigh=0;
      for (int c=0;c<2;++c) {
        float x=raw[c]*inG; for (auto& f:eq[c]) x=f.processSingleSampleRaw(x);
        float m=mudBp.processSample(c,x), h=harshBp.processSample(c,x);
        fullEnv+=slow*(std::abs(x)-fullEnv); mudEnv+=slow*(std::abs(m)-mudEnv); harshEnv+=fast*(std::abs(h)-harshEnv);
        x-=m*v[6]*0.01f*jlimit(0.0f,0.6f,(mudEnv/(fullEnv+1e-6f)-0.35f)*2);
        x-=h*v[7]*0.01f*jlimit(0.0f,0.7f,(harshEnv/(fullEnv+1e-6f)-0.3f)*2);
        float lo,rest; x1.processSample(c,x,lo,rest); x2.processSample(c,rest,band[1][c],band[2][c]); band[0][c]=ap.processSample(c,lo);
      }
      if (learning) {
        dryLow+=band[0][0]*band[0][0]; dryMid+=band[1][0]*band[1][0]; dryHigh+=band[2][0]*band[2][0];
        float un=1/(inG*inG); sum[0]+=dryLow*un; sum[1]+=dryMid*un; sum[2]+=dryHigh*un;
        if (++count>(int)(sr*8)) { learning=false; learned=true; } }
      float g[3]; for (int n=0;n<3;++n) g[n]=comp[n].gain(jmax(std::abs(band[n][0]),std::abs(band[n][1])),v[8+n]*0.01f,n==0 ? slow*4 : fast,slow);
      for (int c=0;c<2;++c) s[c]=band[0][c]*g[0]+band[1][c]*g[1]+band[2][c]*g[2];
      float gg=glue.gain(jmax(std::abs(s[0]),std::abs(s[1])),v[11]*0.007f,fast,slow*0.5f), drive=1+v[12]*0.03f, sat=v[12]*0.01f;
      for (int c=0;c<2;++c) { s[c]*=gg; s[c]+=sat*(std::tanh(s[c]*drive)/std::tanh(drive*0.7f)*0.7f-s[c]); }
      float mid=(s[0]+s[1])*0.5f, side=sideHp.processSample(0,(s[0]-s[1])*0.5f)*v[13]*0.01f;
      s[0]=mid+side; s[1]=mid-side;
      float peak=0;
      for (int c=0;c<2;++c) { s[c]*=db(v[16]); float cl=v[15]*0.01f, t=ceil*(1.6f-cl*0.6f); s[c]+=cl*(t*std::tanh(s[c]/t)-s[c]); if (by) s[c]=raw[c]; peak=jmax(peak,std::abs(s[c])); }
      need[(size_t)pos]=by || peak<=ceil ? 1.0f : ceil/peak;
      float mn=1; for (float q:need) mn=jmin(mn,q);
      rel=mn<rel ? mn : rel+(mn-rel)*slow*0.15f;
      hsum+=rel-hold[(size_t)pos]; hold[(size_t)pos]=rel;
      delay.setSample(0,pos,s[0]); delay.setSample(1,pos,s[1]);
      pos=(pos+1)%look;
      float lg=(float)(hsum/look); worst=jmin(worst,lg);
      float kw=0;
      for (int c=0;c<2;++c) { float o=delay.getSample(c,pos)*lg; if (!by) o=jlimit(-ceil,ceil,o); b.setSample(c,i,o); pk=jmax(pk,std::abs(o));
        float z=k2[c].processSingleSampleRaw(k1[c].processSingleSampleRaw(o)); kw+=z*z; }
      ms+=(kw-ms)/(float)(sr*1.0);
    }
    lufs=-0.691f+10*std::log10(ms+1e-9f); grLim=-Decibels::gainToDecibels(worst); outPeak=pk;
  }
  const String getName() const override { return "Abyssal"; }
  bool acceptsMidi() const override { return false; }
  bool producesMidi() const override { return false; }
  double getTailLengthSeconds() const override { return 0; }
  int getNumPrograms() override { return NPRE; }
  int getCurrentProgram() override { return preset; }
  void setCurrentProgram(int i) override { if (i!=preset) load(i); }
  const String getProgramName(int i) override { return P[i].name; }
  void changeProgramName(int,const String&) override {}
  bool hasEditor() const override { return true; }
  AudioProcessorEditor* createEditor() override;
  void getStateInformation(MemoryBlock& m) override { if (auto x=state.copyState().createXml()) copyXmlToBinary(*x,m); }
  void setStateInformation(const void* d,int s) override { if (auto x=getXmlFromBinary(d,s)) state.replaceState(ValueTree::fromXml(*x)); }
private:
  double sr=44100, hsum=1; int look=132, pos=0; float rel=1, ms=0, fullEnv=0, mudEnv=0, harshEnv=0;
  AudioBuffer<float> delay; std::vector<float> need, hold;
  IIRFilter eq[2][5], k1[2], k2[2];
  dsp::LinkwitzRileyFilter<float> x1,x2,ap; dsp::StateVariableTPTFilter<float> mudBp,harshBp,sideHp;
  Band comp[3], glue;
};
static const Colour deep(0xff022b45), sea(0xff0a7ea4), foam(0xfff2fdff);
struct Look : LookAndFeel_V4 {
  Look() { setColour(ComboBox::backgroundColourId,deep); setColour(ComboBox::outlineColourId,foam); setColour(PopupMenu::backgroundColourId,deep);
    setColour(TextButton::buttonColourId,deep); setColour(TextButton::buttonOnColourId,foam); setColour(TextButton::textColourOnId,deep);
    setColour(Slider::textBoxTextColourId,foam); setColour(Slider::textBoxOutlineColourId,Colours::transparentBlack); }
  void drawRotarySlider(Graphics& g,int x,int y,int w,int h,float pos,float a0,float a1,Slider&) override {
    float cx=x+w*0.5f, cy=y+h*0.5f, R=jmin(w,h)*0.46f, a=a0+pos*(a1-a0);
    Path arc; arc.addCentredArc(cx,cy,R,R,0,a0,a,true); g.setColour(foam); g.strokePath(arc,PathStrokeType(4));
    g.setGradientFill(ColourGradient(foam,cx,cy-R,Colour(0xffa9d8e6),cx,cy+R,false)); g.fillEllipse(cx-R*0.74f,cy-R*0.74f,R*1.48f,R*1.48f);
    g.setColour(deep); g.drawLine(cx+std::sin(a)*R*0.25f,cy-std::cos(a)*R*0.25f,cx+std::sin(a)*R*0.68f,cy-std::cos(a)*R*0.68f,4);
  }
};
class Editor : public AudioProcessorEditor, private Timer {
  Abyss& p; Look look; Slider k[NP]; std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> at[NP];
  ComboBox box; TextButton prev{"<"}, next{">"}, learn{"AUTO LISTEN"}, bypass{"BYPASS"}; float hist[200]={}; float phase=0;
public:
  Editor(Abyss& a):AudioProcessorEditor(a),p(a) {
    setLookAndFeel(&look);
    for (int i=0;i<NP;++i) { k[i].setSliderStyle(Slider::RotaryHorizontalVerticalDrag); k[i].setTextBoxStyle(Slider::TextBoxBelow,false,70,16);
      addAndMakeVisible(k[i]); at[i]=std::make_unique<AudioProcessorValueTreeState::SliderAttachment>(p.state,"p"+String(i),k[i]); k[i].setNumDecimalPlacesToDisplay(1); }
    for (int i=0;i<NPRE;++i) box.addItem(P[i].name,i+1);
    box.setSelectedId(p.preset+1,dontSendNotification);
    box.onChange=[this]{ p.load(box.getSelectedId()-1); };
    prev.onClick=[this]{ box.setSelectedId((p.preset+NPRE-1)%NPRE+1); };
    next.onClick=[this]{ box.setSelectedId((p.preset+1)%NPRE+1); };
    learn.onClick=[this]{ p.startLearn(); };
    bypass.setClickingTogglesState(true); bypass.setToggleState(p.bypass,dontSendNotification);
    bypass.onClick=[this]{ p.bypass=bypass.getToggleState(); };
    for (Component* c:{(Component*)&box,(Component*)&prev,(Component*)&next,(Component*)&learn,(Component*)&bypass}) addAndMakeVisible(c);
    setSize(980,700); startTimerHz(30);
  }
  ~Editor() override { setLookAndFeel(nullptr); }
  void resized() override {
    prev.setBounds(250,20,36,32); box.setBounds(292,20,300,32); next.setBounds(598,20,36,32); learn.setBounds(660,20,160,32); bypass.setBounds(830,20,130,32);
    for (int i=0;i<NP;++i) k[i].setBounds(30+(i%6)*156,272+(i/6)*140,140,108);
  }
  void timerCallback() override {
    if (p.learned.exchange(false)) p.applyLearn();
    learn.setButtonText(p.learning ? "LISTENING..." : "AUTO LISTEN");
    for (int i=0;i<199;++i) hist[i]=hist[i+1];
    hist[199]=p.outPeak; phase+=0.05f; repaint();
  }
  void paint(Graphics& g) override {
    g.setGradientFill(ColourGradient(sea,0,0,Colour(0xff011a2c),0,700,false)); g.fillAll();
    for (int w=0;w<4;++w) { Path wave; wave.startNewSubPath(0,250.0f+w*140);
      for (int x=0;x<=980;x+=14) wave.lineTo((float)x,250+w*140+std::sin(x*0.012f+phase+w)*9);
      g.setColour(foam.withAlpha(0.12f)); g.strokePath(wave,PathStrokeType(2)); }
    g.setColour(foam); g.setFont(Font(FontOptions(32.0f,Font::bold))); g.drawText("ABYSSAL",24,16,220,40,Justification::left);
    g.setColour(deep.withAlpha(0.8f)); g.fillRoundedRectangle(20,70,650,170,18); g.fillRoundedRectangle(690,70,270,170,18);
    g.setColour(foam.withAlpha(0.85f));
    for (int i=0;i<200;++i) { float h=jlimit(1.0f,76.0f,hist[i]*76); g.fillRect(45+i*3.0f,155-h,2.0f,h*2); }
    g.setFont(Font(FontOptions(48.0f,Font::bold))); g.drawText(String(p.lufs.load(),1),690,82,270,56,Justification::centred);
    g.setFont(13.0f); g.drawText("LOUDNESS (LUFS, approx.)",690,138,270,18,Justification::centred);
    float gr=p.grLim; g.drawText("LIMITING "+String(gr,1)+" dB",690,175,270,18,Justification::centred);
    g.drawRect(720,200,210,14); g.fillRect(720.0f,200.0f,jmin(210.0f,gr*26),14.0f);
    static const char* sec[3]={"TONE","DYNAMICS","COLOUR + LOUDNESS"};
    for (int r=0;r<3;++r) g.drawText(sec[r],24,250+r*140,300,16,Justification::left);
    for (int i=0;i<NP;++i) g.drawText(D[i].name,k[i].getX(),k[i].getBottom()+2,140,15,Justification::centred);
  }
};
AudioProcessorEditor* Abyss::createEditor() { return new Editor(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Abyss(); }
