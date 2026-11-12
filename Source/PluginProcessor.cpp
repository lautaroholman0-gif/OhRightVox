#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    juce::NormalisableRange<float> logRange(float lo, float hi)
    {
        juce::NormalisableRange<float> r(lo, hi);
        r.setSkewForCentre(std::sqrt(lo * hi));
        return r;
    }
}

OhRightVoxAudioProcessor::OhRightVoxAudioProcessor()
    : AudioProcessor(BusesProperties()
        .withInput("Input", juce::AudioChannelSet::stereo(), true)
        .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      parameters(*this, nullptr, "PARAMETERS", createParameterLayout())
{
}

juce::AudioProcessorValueTreeState::ParameterLayout OhRightVoxAudioProcessor::createParameterLayout()
{
    using APF = juce::AudioParameterFloat;
    using APB = juce::AudioParameterBool;
    using APC = juce::AudioParameterChoice;
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    // entrada y noise gate
    layout.add(std::make_unique<APF>("inGain", "Input Gain", juce::NormalisableRange<float>(-24.0f, 24.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APB>("gateBypass", "Gate Bypass", false));
    layout.add(std::make_unique<APF>("gateThr", "Gate Threshold", juce::NormalisableRange<float>(-80.0f, -10.0f, 0.5f), -45.0f));
    layout.add(std::make_unique<APF>("gateRel", "Gate Release", logRange(10.0f, 1000.0f), 200.0f));
    layout.add(std::make_unique<APF>("gateAtk", "Gate Attack", logRange(0.5f, 50.0f), 5.0f));

    // EQ de 5 puntos
    layout.add(std::make_unique<APB>("hpfOn", "Low Cut On", true));
    layout.add(std::make_unique<APC>("hpfSlope", "Low Cut Slope", juce::StringArray { "12 dB/oct", "24 dB/oct", "48 dB/oct" }, 0));
    layout.add(std::make_unique<APF>("hpfFreq", "Low Cut Freq", logRange(20.0f, 400.0f), 80.0f));
    layout.add(std::make_unique<APF>("eqLowFreq", "Low Freq", logRange(20.0f, 20000.0f), 120.0f));
    layout.add(std::make_unique<APF>("eqLowGain", "Low Gain", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("eqLowQ", "Low Q", logRange(0.3f, 10.0f), 0.7071f));
    layout.add(std::make_unique<APF>("eqMidFreq", "Mid Freq", logRange(20.0f, 20000.0f), 500.0f));
    layout.add(std::make_unique<APF>("eqMidGain", "Mid Gain", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("eqMidQ", "Mid Q", logRange(0.3f, 10.0f), 0.9f));
    layout.add(std::make_unique<APF>("eqHiMidFreq", "Hi-Mid Freq", logRange(20.0f, 20000.0f), 3000.0f));
    layout.add(std::make_unique<APF>("eqHiMidGain", "Hi-Mid Gain", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("eqHiMidQ", "Hi-Mid Q", logRange(0.3f, 10.0f), 1.0f));
    layout.add(std::make_unique<APF>("eqHighFreq", "High Freq", logRange(20.0f, 20000.0f), 10000.0f));
    layout.add(std::make_unique<APF>("eqHighGain", "High Gain", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("eqHighQ", "High Q", logRange(0.3f, 10.0f), 0.7071f));
    layout.add(std::make_unique<APF>("eqLoMidFreq", "Lo-Mid Freq", logRange(20.0f, 20000.0f), 250.0f));
    layout.add(std::make_unique<APF>("eqLoMidGain", "Lo-Mid Gain", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("eqLoMidQ", "Lo-Mid Q", logRange(0.3f, 10.0f), 1.0f));
    layout.add(std::make_unique<APF>("eqPresFreq", "Presence Freq", logRange(20.0f, 20000.0f), 6000.0f));
    layout.add(std::make_unique<APF>("eqPresGain", "Presence Gain", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("eqPresQ", "Presence Q", logRange(0.3f, 10.0f), 1.0f));
    // EQ de puntos libres: tipo y encendido de cada punto, 2 puntos extra y filtro de agudos
    {
        static const char* bid[8]  = { "eqLow", "eqMid", "eqHiMid", "eqHigh", "eqLoMid", "eqPres", "eqX1", "eqX2" };
        static const int   btype[8] = { 1, 0, 0, 2, 0, 0, 0, 0 };   // 0 campana, 1 repisa de graves, 2 repisa de agudos
        for (int b = 0; b < 8; ++b)
        {
            const juce::String id (bid[b]);
            if (b >= 6)
            {
                layout.add(std::make_unique<APF>(id + "Freq", "Band " + juce::String(b + 1) + " Freq", logRange(20.0f, 20000.0f), b == 6 ? 1200.0f : 4000.0f));
                layout.add(std::make_unique<APF>(id + "Gain", "Band " + juce::String(b + 1) + " Gain", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));
                layout.add(std::make_unique<APF>(id + "Q", "Band " + juce::String(b + 1) + " Q", logRange(0.3f, 10.0f), 1.0f));
            }
            layout.add(std::make_unique<APC>(id + "Type", "Band " + juce::String(b + 1) + " Type", juce::StringArray { "Bell", "Low Shelf", "High Shelf" }, btype[b]));
            layout.add(std::make_unique<APB>(id + "On", "Band " + juce::String(b + 1) + " On", b < 6));
        }
        layout.add(std::make_unique<APB>("lpfOn", "High Cut On", false));
        layout.add(std::make_unique<APC>("lpfSlope", "High Cut Slope", juce::StringArray { "12 dB/oct", "24 dB/oct", "48 dB/oct" }, 0));
        layout.add(std::make_unique<APF>("lpfFreq", "High Cut Freq", logRange(1000.0f, 20000.0f), 20000.0f));
    }

    // de-esser (antes del compresor rápido)
    layout.add(std::make_unique<APB>("deessOn", "De-esser On", true));
    layout.add(std::make_unique<APF>("deessAmount", "De-esser Amount", juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 30.0f));
    layout.add(std::make_unique<APB>("deessWide", "De-esser Wide", false));
    layout.add(std::make_unique<APB>("hq", "HQ Mode", false));
    layout.add(std::make_unique<APF>("deessFreq", "De-esser Frequency", logRange(2000.0f, 12000.0f), 6500.0f));

    // compresor rápido (estilo 1176)
    layout.add(std::make_unique<APB>("sslOn", "SSL Comp On", false));
    layout.add(std::make_unique<APF>("sslThr", "SSL Threshold", juce::NormalisableRange<float>(-30.0f, 0.0f, 0.1f), -12.0f));
    layout.add(std::make_unique<APC>("sslRatio", "SSL Ratio", juce::StringArray { "2:1", "4:1", "10:1" }, 1));
    layout.add(std::make_unique<APC>("sslAtk", "SSL Attack", juce::StringArray { "0.1", "0.3", "1", "3", "10", "30" }, 2));
    layout.add(std::make_unique<APC>("sslRel", "SSL Release", juce::StringArray { "0.1", "0.3", "0.6", "1.2", "AUTO" }, 2));
    layout.add(std::make_unique<APF>("sslMakeup", "SSL Makeup", juce::NormalisableRange<float>(0.0f, 15.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("sslMix", "SSL Mix", juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 100.0f));
    layout.add(std::make_unique<APB>("c76On", "Fast Comp On", true));
    layout.add(std::make_unique<APF>("c76In", "Fast Input", juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 33.3f));
    layout.add(std::make_unique<APF>("c76Atk", "Fast Attack", logRange(0.02f, 0.8f), 0.2f));
    layout.add(std::make_unique<APF>("c76Rel", "Fast Release", logRange(50.0f, 1100.0f), 250.0f));
    layout.add(std::make_unique<APF>("c76Out", "Fast Output", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APC>("c76Ratio", "Fast Ratio", juce::StringArray { "4:1", "8:1", "12:1", "20:1", "ALL" }, 0));

    // compresor suave (estilo LA-2A)
    layout.add(std::make_unique<APB>("laOn", "Smooth Comp On", true));
    layout.add(std::make_unique<APF>("laPeak", "Peak Reduction", juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 35.0f));
    layout.add(std::make_unique<APF>("laGain", "Smooth Gain", juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 15.0f));
    layout.add(std::make_unique<APC>("laMode", "Smooth Mode", juce::StringArray { "COMPRESS", "LIMIT" }, 0));

    // delay
    // SFX: efectos de voz (antes del delay y la reverb)
    layout.add(std::make_unique<APB>("sfxOn", "SFX On", true));
    layout.add(std::make_unique<APB>("sfxDry", "SFX Original Voice", true));
    {
        const char* ids[7]   = { "sfxDouble", "sfxChorus", "sfxWide", "sfxSlap", "sfxLofi", "sfxRadio", "sfxTape" };
        const char* names[7] = { "Double", "Chorus", "Wide", "Slap", "Lo-Fi", "Radio", "Tape" };
        for (int i = 0; i < 7; ++i)
        {
            layout.add(std::make_unique<APB>(ids[i], juce::String("SFX ") + names[i], false));
            layout.add(std::make_unique<APF>(juce::String(ids[i]) + "Mix", juce::String("SFX ") + names[i] + " Mix",
                                             juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.5f));
        }
    }
    layout.add(std::make_unique<APF>("sfxP2", "SFX Width", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.7f));
    layout.add(std::make_unique<APF>("sfxP3", "SFX Motion", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.4f));
    layout.add(std::make_unique<APF>("sfxTone", "SFX Tone", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.75f));

    layout.add(std::make_unique<APF>("delayLow", "Delay Low Cut", logRange(20.0f, 2000.0f), 20.0f));
    layout.add(std::make_unique<APF>("delayHigh", "Delay High Cut", logRange(500.0f, 20000.0f), 20000.0f));
    layout.add(std::make_unique<APF>("reverbLow", "Reverb Low Cut", logRange(20.0f, 2000.0f), 20.0f));
    layout.add(std::make_unique<APF>("reverbHigh", "Reverb High Cut", logRange(500.0f, 20000.0f), 20000.0f));
    layout.add(std::make_unique<APB>("delayOn", "Delay On", true));
    layout.add(std::make_unique<APB>("delaySync", "Delay Sync", false));
    layout.add(std::make_unique<APC>("delayDiv", "Delay Note", juce::StringArray { "1/1", "1/2", "1/2 D", "1/2 T", "1/4", "1/4 D", "1/4 T", "1/8", "1/8 D", "1/8 T", "1/16", "1/16 D", "1/16 T", "1/32" }, 7));
    layout.add(std::make_unique<APC>("delayType", "Delay Type", juce::StringArray { "Tape", "Analog", "Digital", "Ping-Pong" }, 0));
    layout.add(std::make_unique<APF>("delayTime", "Delay Time", logRange(20.0f, 1000.0f), 250.0f));
    layout.add(std::make_unique<APF>("delayFeedback", "Delay Feedback", juce::NormalisableRange<float>(0.0f, 0.9f, 0.01f), 0.3f));
    layout.add(std::make_unique<APF>("delayMix", "Delay Mix", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.0f));

    // reverb
    layout.add(std::make_unique<APB>("reverbOn", "Reverb On", true));
    layout.add(std::make_unique<APC>("reverbType", "Reverb Type", juce::StringArray { "Plate", "Hall", "Room", "Ambience" }, 0));
    layout.add(std::make_unique<APF>("reverbSize", "Reverb Size", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.5f));
    layout.add(std::make_unique<APF>("reverbDecay", "Reverb Decay", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.5f));
    layout.add(std::make_unique<APF>("reverbPre", "Reverb Pre-Delay", juce::NormalisableRange<float>(0.0f, 250.0f, 1.0f), 20.0f));
    layout.add(std::make_unique<APF>("reverbDuck", "Reverb Duck", juce::NormalisableRange<float>(0.0f, 100.0f, 1.0f), 0.0f));
    layout.add(std::make_unique<APF>("reverbMix", "Reverb Mix", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.0f));

    // EQ tipo Pultec (al final de la cadena)
    layout.add(std::make_unique<APB>("pultOn", "Tube EQ On", true));
    layout.add(std::make_unique<APC>("pultLowFreq", "Tube EQ Low Freq", juce::StringArray { "20 Hz", "30 Hz", "60 Hz", "100 Hz" }, 2));
    layout.add(std::make_unique<APF>("pultLowBoost", "Tube EQ Low Boost", juce::NormalisableRange<float>(0.0f, 10.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("pultLowAtten", "Tube EQ Low Atten", juce::NormalisableRange<float>(0.0f, 10.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APC>("pultHiFreq", "Tube EQ High Freq", juce::StringArray { "3 kHz", "4 kHz", "5 kHz", "8 kHz", "10 kHz", "12 kHz", "16 kHz" }, 3));
    layout.add(std::make_unique<APF>("pultHiBoost", "Tube EQ High Boost", juce::NormalisableRange<float>(0.0f, 10.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("pultHiBw", "Tube EQ Bandwidth", juce::NormalisableRange<float>(0.0f, 10.0f, 0.1f), 5.0f));
    layout.add(std::make_unique<APC>("pultAttFreq", "Tube EQ Atten Freq", juce::StringArray { "5 kHz", "10 kHz", "20 kHz" }, 1));
    layout.add(std::make_unique<APF>("pultHiAtten", "Tube EQ High Atten", juce::NormalisableRange<float>(0.0f, 10.0f, 0.1f), 0.0f));

    layout.add(std::make_unique<APF>("output", "Output Trim", juce::NormalisableRange<float>(-18.0f, 12.0f, 0.1f), 0.0f));
    // v17: DENSITY, color del EQ y ducking del delay
    layout.add(std::make_unique<APB>("densOn", "Density On", false));
    layout.add(std::make_unique<APF>("densAmt", "Density Amount", juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 3.0f));
    layout.add(std::make_unique<APC>("densSpeed", "Density Speed", juce::StringArray { "FAST", "MED", "SLOW" }, 1));
    layout.add(std::make_unique<APF>("densDepth", "Density Depth", juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 100.0f));
    layout.add(std::make_unique<APF>("densUp", "Density Upward", juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 100.0f));
    layout.add(std::make_unique<APF>("densDown", "Density Downward", juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 100.0f));
    layout.add(std::make_unique<APF>("densThr", "Density Threshold", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("densLowG", "Density Low Gain", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("densMidG", "Density Mid Gain", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("densHighG", "Density High Gain", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("densXLo", "Density Low Crossover", juce::NormalisableRange<float>(60.0f, 400.0f, 1.0f, 0.5f), 88.0f));
    layout.add(std::make_unique<APF>("densXHi", "Density High Crossover", juce::NormalisableRange<float>(1500.0f, 6000.0f, 1.0f, 0.5f), 2500.0f));
    layout.add(std::make_unique<APF>("densOut", "Density Output", juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APB>("eqColor", "EQ Color", false));
    // TUBE-5 EQ
    layout.add(std::make_unique<APB>("vtOn", "Tube-5 On", false));
    layout.add(std::make_unique<APC>("vtLoCutF", "Tube-5 Low Cut Freq", juce::StringArray { "30", "40", "100", "400" }, 1));
    layout.add(std::make_unique<APF>("vtLoCut", "Tube-5 Low Cut", juce::NormalisableRange<float>(0.0f, 18.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APC>("vtLoBoostF", "Tube-5 Low Boost Freq", juce::StringArray { "20", "40", "60", "100", "140" }, 4));
    layout.add(std::make_unique<APF>("vtLoBoost", "Tube-5 Low Boost", juce::NormalisableRange<float>(0.0f, 16.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APC>("vtMidF", "Tube-5 Mid Cut Freq", juce::StringArray { "200", "300", "400", "500", "600", "700", "1.5k", "3k" }, 0));
    layout.add(std::make_unique<APF>("vtMid", "Tube-5 Mid Cut", juce::NormalisableRange<float>(0.0f, 16.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APC>("vtHiBoostF", "Tube-5 High Boost Freq", juce::StringArray { "4k", "5k", "8k", "10k", "12k", "16k" }, 4));
    layout.add(std::make_unique<APF>("vtHiBoost", "Tube-5 High Boost", juce::NormalisableRange<float>(0.0f, 14.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("vtHfQ", "Tube-5 HF Q", juce::NormalisableRange<float>(0.6f, 1.7f, 0.01f), 0.8f));
    layout.add(std::make_unique<APC>("vtHiCutF", "Tube-5 High Cut Freq", juce::StringArray { "1.7k", "4k", "10k", "28k" }, 1));
    layout.add(std::make_unique<APF>("vtHiCut", "Tube-5 High Cut", juce::NormalisableRange<float>(0.0f, 14.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("vtIn", "Tube-5 Input Level", juce::NormalisableRange<float>(-9.0f, 9.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APF>("delayDuck", "Delay Duck", juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 0.0f));
    layout.add(std::make_unique<APB>("bypass", "Bypass", false));
    return layout;
}

void OhRightVoxAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) samplesPerBlock,
                                  (juce::uint32) getTotalNumOutputChannels() };
    reverb.prepare(spec);
    reverb.reset();
    laLen = juce::jmax(1, (int) std::lround(sampleRate * 0.002));
    for (auto& b : laBuf) b.assign((size_t) laLen, 0.0f);
    laPos = 0;
    setLatencySamples(laLen);
    fdn.prepare(sampleRate); fdn.reset(); revDuckEnv = 0.0f; revDuckGain = 1.0f;
    {
        juce::dsp::ProcessSpec ds { sampleRate, (juce::uint32) samplesPerBlock, 2 };
        using T = juce::dsp::LinkwitzRileyFilterType;
        dLp1.setType(T::lowpass);  dHp1.setType(T::highpass);
        dLp2.setType(T::lowpass);  dHp2.setType(T::highpass);  dAp2.setType(T::allpass);
        dLp1.setCutoffFrequency(88.0f);   dHp1.setCutoffFrequency(88.0f);
        dLp2.setCutoffFrequency(2500.0f); dHp2.setCutoffFrequency(2500.0f); dAp2.setCutoffFrequency(2500.0f);
        for (auto* f : { &dLp1, &dHp1, &dLp2, &dHp2, &dAp2 }) { f->prepare(ds); f->reset(); }
        for (auto& v : dEnv) v = 0.0f;
        for (auto& v : dGainDb) v = 0.0f;
        duckEnv = 0.0f; duckGain = 1.0f;
        for (auto& a : adaaFet) a.reset();
        for (auto& a : adaaTape) a.reset();
        for (auto& a : adaaColor) a.reset();
        for (auto& a : adaaVt) a.reset();
        for (int c = 0; c < 2; ++c) { vtLoCut[c].reset(); vtLoBoost[c].reset(); vtMid[c].reset(); vtHiBoost[c].reset(); vtHiCut[c].reset(); }
        for (auto& v : vtCache) v = -1.0e9f;
        for (int c = 0; c < 2; ++c) { adaaRadio[c].reset(); adaaRadio2[c].reset(); }
        for (int c = 0; c < 2; ++c) { osColor[c] = {}; osFet[c] = {}; osVt[c] = {}; osTape[c] = {}; osDly[c] = {}; }
        radioEnv[0] = radioEnv[1] = radioDc[0] = radioDc[1] = 0.0f; deessLowEnv = sibSm = 0.0f; for (auto& r : dsLow) r[0] = r[1] = 0.0f;
    }
    for (int c = 0; c < 2; ++c)
    {
        hpf[c].reset(); for (auto& hx : hpfX[c]) hx.reset(); lpf[c].reset(); for (auto& lx : lpfX[c]) lx.reset(); for (auto& bf : bandF[c]) bf.reset();
    }
    for (auto& v : eqCache) v = -1.0e9f;   // fuerza a recalcular los filtros
    state1176 = stF1176 = stS1176 = stateLA = 0.0f; laMs = 0.0f;
    gateEnv = 0.0f; gateGain = 1.0f; gateOpen = false; gateHold = 0;
    for (int c = 0; c < 2; ++c)
    {
        deessBand[c].reset(); pLowB[c].reset(); pLowA[c].reset(); pHiB[c].reset(); pHiA[c].reset();
    }
    deessCache = -1.0f; deessEnv = 0.0f; deessState = 0.0f;
    for (auto& v : listenBuf) v.assign((size_t) juce::jmax(samplesPerBlock, 8192), 0.0f);
    for (auto& v : eqSoloBuf) v.assign((size_t) juce::jmax(samplesPerBlock, 8192), 0.0f);
    for (auto& f : soloF) f.reset();
    soloCache[0] = -2.0f;
    for (auto& v : pultCache) v = -1.0e9f;
    reverbBuf.setSize(2, juce::jmax(samplesPerBlock, 64), false, true, true);
    sfxSize = (int) (sampleRate * 0.1) + 8;
    for (auto& b : sfxBuf) b.assign((size_t) sfxSize, 0.0f);
    sfxWrite = 0; for (auto& r : sfxLp) r[0] = r[1] = 0.0f; for (auto& r : sfxLp2) r[0] = r[1] = 0.0f; for (auto& r : sfxHp) r[0] = r[1] = 0.0f; tapeLp[0] = tapeLp[1] = 0.0f;
    for (auto& r : radioHp) r[0] = r[1] = 0.0f; for (auto& r : radioLp) r[0] = r[1] = r[2] = 0.0f; lofiHold[0] = lofiHold[1] = 0.0f; lofiCount = 0;
    delaySize = (int) (sampleRate * 4.1) + 8;   // alcanza para 1/1 a 60 BPM
    for (auto& b : preBuf) b.assign((size_t) ((int) (sampleRate * 0.3) + 8), 0.0f);
    preWrite = 0; revTypeCache = -1; reverbWasOn = true;
    for (int c = 0; c < 2; ++c) { wetHp[c].reset(); wetLp[c].reset(); }
    for (auto& b : delayBuf) b.assign((size_t) delaySize, 0.0f);
    delayWrite = 0; fbLp[0] = fbLp[1] = 0.0f; lfoPhase = 0.0f;
    dTimeSm = -1.0f; dWetSm = 0.0f; dNormSm = 1.0f; dFbSm = 0.0f;
    for (auto& e : dEq) for (auto& v : e) v = 0.0f;
    for (int c = 0; c < 2; ++c) { revLo[c].reset(); revHi[c].reset(); }
}

void OhRightVoxAudioProcessor::releaseResources() {}

bool OhRightVoxAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    return in == out && (out == juce::AudioChannelSet::mono()
                         || out == juce::AudioChannelSet::stereo());
}

void OhRightVoxAudioProcessor::updateEq(const float (&v)[44])
{
    bool changed = false;
    for (int i = 0; i < 44; ++i)
        if (std::abs(v[i] - eqCache[i]) > 1.0e-6f) changed = true;
    if (! changed) return;
    for (int i = 0; i < 44; ++i) eqCache[i] = v[i];

    using C = juce::dsp::IIR::Coefficients<float>;
    const double sr = currentSampleRate;
    const float nyq = (float) (0.45 * sr);
    auto g = [](float db) { return juce::Decibels::decibelsToGain(db); };
    // cortes: 12 dB/oct (1 etapa), 24 (2 etapas Butterworth) o 48 (4 etapas Butterworth)
    static const float q24[2] = { 0.5412f, 1.3066f };
    static const float q48[4] = { 0.5098f, 0.6013f, 0.8999f, 2.5629f };
    auto cutQ = [&](int slope, int k) { return slope == 0 ? 0.7071f : (slope == 1 ? q24[juce::jmin(k, 1)] : q48[juce::jmin(k, 3)]); };
    const int hs = juce::jlimit(0, 2, juce::roundToInt(v[1]));
    hpfStages = hs == 0 ? 1 : (hs == 1 ? 2 : 4);
    auto cHpf = C::makeHighPass(sr, juce::jmin(v[0], nyq), cutQ(hs, 0));
    C::Ptr cHpfX[3];
    for (int k = 0; k < 3; ++k) cHpfX[k] = C::makeHighPass(sr, juce::jmin(v[0], nyq), hs == 0 ? 0.7071f : cutQ(hs, k + 1));
    const int ls = juce::jlimit(0, 2, juce::roundToInt(v[3]));
    lpfStages = ls == 0 ? 1 : (ls == 1 ? 2 : 4);
    auto cLpf = C::makeLowPass(sr, juce::jlimit(20.0f, nyq, v[2]), cutQ(ls, 0));
    C::Ptr cLpfX[3];
    for (int k = 0; k < 3; ++k) cLpfX[k] = C::makeLowPass(sr, juce::jlimit(20.0f, nyq, v[2]), ls == 0 ? 0.7071f : cutQ(ls, k + 1));
    C::Ptr cb[8];
    for (int b = 0; b < 8; ++b)
    {
        const float* q = v + 4 + b * 5;   // freq, gain, Q, tipo, encendido
        const bool on = q[4] > 0.5f && std::abs(q[1]) > 1.0e-4f;
        const float gf = on ? g(q[1]) : 1.0f;
        const float f = juce::jlimit(20.0f, nyq, q[0]);
        const int type = juce::jlimit(0, 2, juce::roundToInt(q[3]));
        if (type == 1)      cb[b] = C::makeLowShelf(sr, f, juce::jlimit(0.3f, 4.0f, q[2]), gf);
        else if (type == 2) cb[b] = C::makeHighShelf(sr, f, juce::jlimit(0.3f, 4.0f, q[2]), gf);
        else                cb[b] = orvdsp::peakMatched(sr, f, q[2], gf);
    }
    for (int c = 0; c < 2; ++c)
    {
        *hpf[c].coefficients = *cHpf;
        for (int k = 0; k < 3; ++k) *hpfX[c][k].coefficients = *cHpfX[k];
        *lpf[c].coefficients = *cLpf;
        for (int k = 0; k < 3; ++k) *lpfX[c][k].coefficients = *cLpfX[k];
        for (int b = 0; b < 8; ++b) *bandF[c][b].coefficients = *cb[b];
    }
}

void OhRightVoxAudioProcessor::updateVt(const float (&v)[11])
{
    bool changed = false;
    for (int i = 0; i < 11; ++i)
        if (std::abs(v[i] - vtCache[i]) > 1.0e-6f) changed = true;
    if (! changed) return;
    for (int i = 0; i < 11; ++i) vtCache[i] = v[i];
    using C = juce::dsp::IIR::Coefficients<float>;
    const double sr = currentSampleRate;
    const float nyq = (float) (0.45 * sr);
    auto g = [](float db) { return juce::Decibels::decibelsToGain(db); };
    auto c1 = C::makeLowShelf(sr, juce::jmin(v[0], nyq), 0.6f, g(-v[1]));
    auto c2 = C::makeLowShelf(sr, juce::jmin(v[2], nyq), 0.6f, g(v[3]));
    auto c3 = C::makePeakFilter(sr, juce::jmin(v[4], nyq), 0.8f, g(-v[5]));
    auto c4 = C::makePeakFilter(sr, juce::jmin(v[6], nyq), v[8], g(v[7]));
    auto c5 = C::makeHighShelf(sr, juce::jmin(v[9], nyq), 0.6f, g(-v[10]));
    for (int c = 0; c < 2; ++c)
    {
        *vtLoCut[c].coefficients = *c1;   *vtLoBoost[c].coefficients = *c2;  *vtMid[c].coefficients = *c3;
        *vtHiBoost[c].coefficients = *c4; *vtHiCut[c].coefficients = *c5;
    }
}

void OhRightVoxAudioProcessor::updatePultec(const orvdsp::PultecSettings& st)
{
    bool changed = false;
    for (int i = 0; i < 8; ++i)
        if (std::abs(st.v[i] - pultCache[i]) > 1.0e-6f) changed = true;
    if (! changed) return;
    for (int i = 0; i < 8; ++i) pultCache[i] = st.v[i];

    orvdsp::C::Ptr c[4];
    orvdsp::pultecCoeffs(currentSampleRate, st, c);
    for (int ch = 0; ch < 2; ++ch)
    {
        *pLowB[ch].coefficients = *c[0]; *pLowA[ch].coefficients = *c[1];
        *pHiB[ch].coefficients = *c[2];  *pHiA[ch].coefficients = *c[3];
    }
}

void OhRightVoxAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int inputChannels = getTotalNumInputChannels();
    const int outputChannels = getTotalNumOutputChannels();
    const int numSamples = buffer.getNumSamples();
    for (int ch = inputChannels; ch < outputChannels; ++ch)
        buffer.clear(ch, 0, numSamples);

    const int numCh = juce::jmin(inputChannels, 2);
    if (numCh == 0) return;

    auto P = [this](const char* id) { return parameters.getRawParameterValue(id)->load(); };
    const float sr = (float) currentSampleRate;
    const float twoPi = juce::MathConstants<float>::twoPi;

    // BYPASS total: se guarda la señal de entrada y al final se mezcla suave (sin clics)
    const bool bypassed = P("bypass") > 0.5f;
    if (dryBuf.getNumChannels() < numCh || dryBuf.getNumSamples() < numSamples)
        dryBuf.setSize(2, juce::jmax(numSamples, 2048), false, false, true);

    const float inGainLin = juce::Decibels::decibelsToGain(P("inGain"));

    // noise gate
    const bool gateActive = P("gateBypass") < 0.5f;
    const float gateThr = P("gateThr");
    const float atkG = std::exp(-1.0f / (P("gateAtk") * 0.001f * sr));
    const float relG = std::exp(-1.0f / (P("gateRel") * 0.001f * sr));
    const float detRel = std::exp(-1.0f / (0.04f * sr));
    const int holdSamples = (int) (0.03f * sr);

    // EQ
    const bool hpfOn = P("hpfOn") > 0.5f;
    const bool lpfOn = P("lpfOn") > 0.5f;
    float eqv[44];
    {
        static const char* const bidN[8][5] = {
            { "eqLowFreq", "eqLowGain", "eqLowQ", "eqLowType", "eqLowOn" }, { "eqMidFreq", "eqMidGain", "eqMidQ", "eqMidType", "eqMidOn" },
            { "eqHiMidFreq", "eqHiMidGain", "eqHiMidQ", "eqHiMidType", "eqHiMidOn" }, { "eqHighFreq", "eqHighGain", "eqHighQ", "eqHighType", "eqHighOn" },
            { "eqLoMidFreq", "eqLoMidGain", "eqLoMidQ", "eqLoMidType", "eqLoMidOn" }, { "eqPresFreq", "eqPresGain", "eqPresQ", "eqPresType", "eqPresOn" },
            { "eqX1Freq", "eqX1Gain", "eqX1Q", "eqX1Type", "eqX1On" }, { "eqX2Freq", "eqX2Gain", "eqX2Q", "eqX2Type", "eqX2On" } };
        eqv[0] = P("hpfFreq"); eqv[1] = P("hpfSlope"); eqv[2] = P("lpfFreq"); eqv[3] = P("lpfSlope");
        for (int b = 0; b < 8; ++b) for (int k = 0; k < 5; ++k) eqv[4 + b * 5 + k] = P(bidN[b][k]);
    }
    updateEq(eqv);

    // SOLO de un punto del EQ: se escucha solo la zona que ese punto toca (clic derecho sobre el punto)
    int soloIdx = eqSolo.load();
    if (soloIdx >= 0 && (size_t) numSamples > eqSoloBuf[0].size()) soloIdx = -1;
    if (soloIdx >= 0)
    {
        // nodos: 0 = LOW CUT, 1..8 = puntos del EQ, 9 = HIGH CUT
        static const char* fId[10] = { "hpfFreq", "eqLowFreq", "eqMidFreq", "eqHiMidFreq", "eqHighFreq", "eqLoMidFreq", "eqPresFreq", "eqX1Freq", "eqX2Freq", "lpfFreq" };
        static const char* qId[10] = { nullptr, "eqLowQ", "eqMidQ", "eqHiMidQ", "eqHighQ", "eqLoMidQ", "eqPresQ", "eqX1Q", "eqX2Q", nullptr };
        static const char* tId[10] = { nullptr, "eqLowType", "eqMidType", "eqHiMidType", "eqHighType", "eqLoMidType", "eqPresType", "eqX1Type", "eqX2Type", nullptr };
        soloIdx = juce::jlimit(0, 9, soloIdx);
        const float sf = P(fId[soloIdx]);
        const float sq = qId[soloIdx] != nullptr ? P(qId[soloIdx]) : 0.7071f;
        const int st = tId[soloIdx] != nullptr ? juce::roundToInt(P(tId[soloIdx])) : -1;
        if (std::abs(soloCache[0] - (float) soloIdx) > 0.5f || std::abs(soloCache[1] - sf) > 1.0e-4f || std::abs(soloCache[2] - sq - (float) st * 100.0f) > 1.0e-4f)
        {
            soloCache[0] = (float) soloIdx; soloCache[1] = sf; soloCache[2] = sq + (float) st * 100.0f;
            const float fq = juce::jmin(sf, (float) (0.45 * currentSampleRate));
            orvdsp::C::Ptr cs;
            if (soloIdx == 0 || st == 1)           cs = orvdsp::C::makeLowPass(currentSampleRate, fq, 0.7071f);    // lo que cortan / mueven los graves
            else if (soloIdx == 9 || st == 2)      cs = orvdsp::C::makeHighPass(currentSampleRate, fq, 0.7071f);   // lo que mueven los agudos
            else                                   cs = orvdsp::C::makeBandPass(currentSampleRate, fq, sq);        // banda alrededor del punto
            for (int c = 0; c < 2; ++c) *soloF[c].coefficients = *cs;
        }
    }
    else soloCache[0] = -2.0f;

    // de-esser: solo reduce la banda de las eses, el resto de la voz queda intacto
    const bool deessOn = P("deessOn") > 0.5f;
    const bool hq = P("hq") > 0.5f;   // modo HQ: los saturadores trabajan al doble de velocidad (menos aliasing)
    const bool deessWide = P("deessWide") > 0.5f;   // WIDE: baja toda la voz cuando hay una ese (si no: solo la banda de las eses)
    const float deessFreq = P("deessFreq");
    if (std::abs(deessFreq - deessCache) > 1.0e-3f)
    {
        deessCache = deessFreq;
        auto dc = orvdsp::deessBand(currentSampleRate, deessFreq);
        for (int c = 0; c < 2; ++c) *deessBand[c].coefficients = *dc;
    }
    const float deessThr = juce::jmap(P("deessAmount"), 0.0f, 100.0f, -8.0f, -48.0f);
    const float deessDet = std::exp(-1.0f / (0.030f * sr));
    const float deessAtk = std::exp(-1.0f / (0.0005f * sr));
    const float deessRel = std::exp(-1.0f / (0.050f * sr));
    const float dsLowA = std::exp(-6.2831853f * (0.4f * deessFreq) / (float) sr);
    const float sibAtk = std::exp(-1.0f / (0.0008f * sr)), sibRel = std::exp(-1.0f / (0.020f * sr));
    const float deessGateLin = juce::Decibels::decibelsToGain(deessThr - 12.0f);   // el SOLO calla cuando no hay nada cerca del umbral
    const bool listening = deessOn && deessListen.load() && (size_t) numSamples <= listenBuf[0].size();

    // compresor rápido (estilo 1176 Rev A: ataque muy rápido, soltado en dos etapas, algo de "grit")
    static const float ratios1176[5] = { 4.0f, 8.0f, 12.0f, 20.0f, 12.0f };
    // compresor de canal tipo SSL (VCA, de golpe y pegada)
    const bool sslOn = P("sslOn") > 0.5f;
    const float sslThr = P("sslThr");
    static const float sslRatios[3] = { 2.0f, 4.0f, 10.0f }, sslAtks[6] = { 0.1f, 0.3f, 1.0f, 3.0f, 10.0f, 30.0f }, sslRels[4] = { 0.1f, 0.3f, 0.6f, 1.2f };
    const float sslSlope = 1.0f - 1.0f / sslRatios[juce::jlimit(0, 2, juce::roundToInt(P("sslRatio")))];
    const bool sslAuto = juce::roundToInt(P("sslRel")) >= 4;
    const float sslAtkC = std::exp(-1.0f / (sslAtks[juce::jlimit(0, 5, juce::roundToInt(P("sslAtk")))] * 0.001f * sr));
    const float sslRelMain = sslAuto ? 0.25f : sslRels[juce::jlimit(0, 3, juce::roundToInt(P("sslRel")))];
    const float sslRelC = std::exp(-1.0f / (sslRelMain * sr));
    const float sslRelSlowC = std::exp(-1.0f / (1.4f * sr));
    const float sslMakeupG = juce::Decibels::decibelsToGain(P("sslMakeup"));
    const float sslMixV = P("sslMix") * 0.01f;
    float maxGrSSL = 0.0f;

    const bool c76On = P("c76On") > 0.5f;
    const int ratioIdx1176 = juce::jlimit(0, 4, juce::roundToInt(P("c76Ratio")));
    const bool all1176 = ratioIdx1176 == 4;                 // "todos los botones": agresivo y sucio
    const float thr1176 = -4.0f - P("c76In") * 0.3f - (all1176 ? 3.0f : 0.0f);
    const float ratio1176 = ratios1176[ratioIdx1176];
    const float knee1176 = all1176 ? 10.0f : 6.0f;
    const float atkMs1176 = P("c76Atk") * (all1176 ? 0.5f : 1.0f);
    const float relMs1176 = P("c76Rel") * (all1176 ? 0.6f : 1.0f);
    const float atkF1176 = std::exp(-1.0f / (juce::jmax(0.01f, atkMs1176) * 0.001f * sr));
    const float atkS1176 = std::exp(-1.0f / (juce::jmax(0.01f, atkMs1176) * 6.0f * 0.001f * sr));
    const float relF1176 = std::exp(-1.0f / (juce::jmax(15.0f, relMs1176 * 0.2f) * 0.001f * sr));
    const float relS1176 = std::exp(-1.0f / (relMs1176 * 0.001f * sr));
    const float out1176Db = P("c76Out");

    // compresor suave (liberación que depende de cuánto comprime, como un óptico)
    const bool laOn = P("laOn") > 0.5f;
    const float thrLA = -P("laPeak") * 0.4f;
    const float slopeLA = 1.0f - 1.0f / (juce::roundToInt(P("laMode")) == 1 ? 12.0f : 3.0f);
    const float kneeLA = 8.0f;
    const float makeupLA = P("laGain") * 0.2f;   // 0..100 -> 0..+20 dB
    const float atkLA = std::exp(-1.0f / (0.010f * sr));
    const float vtDcA = 1.0f - std::exp(-6.2831853f * 35.0f / (float) sr);
    const float laDetK = 1.0f - std::exp(-1.0f / (0.012f * sr));
    const float relFastLA = std::exp(-1.0f / (0.06f * sr));
    const float relSlowLA = std::exp(-1.0f / (1.2f * sr));

    // DENSITY (3 bandas: 88 Hz / 2,5 kHz). Sube lo suave y baja lo fuerte de cada banda; MIX en paralelo.
    const bool densOn = P("densOn") > 0.5f && P("densAmt") > 0.01f;
    const float densDepth = P("densDepth") * 0.01f;      // 100 % = las bandas trabajan a fondo; AMOUNT las mezcla en paralelo
    const float densUp = P("densUp") * 0.01f, densDown = P("densDown") * 0.01f, densThr = P("densThr");
    const float densBandG[3] = { juce::Decibels::decibelsToGain(P("densLowG")), juce::Decibels::decibelsToGain(P("densMidG")), juce::Decibels::decibelsToGain(P("densHighG")) };
    const float densOutG = juce::Decibels::decibelsToGain(P("densOut"));
    {
        const float xl = P("densXLo"), xh = P("densXHi");
        if (std::abs(xl - densLastXLo) > 0.5f) { dLp1.setCutoffFrequency(xl); dHp1.setCutoffFrequency(xl); densLastXLo = xl; }
        if (std::abs(xh - densLastXHi) > 0.5f) { dLp2.setCutoffFrequency(xh); dHp2.setCutoffFrequency(xh); dAp2.setCutoffFrequency(xh); densLastXHi = xh; }
    }
    const float densMix = P("densAmt") * 0.01f;
    const float densT = 0.5f * (float) juce::jlimit(0, 2, juce::roundToInt(P("densSpeed")));   // FAST / MED / SLOW
    const float densAtk = std::exp(-1.0f / ((0.0005f + 0.009f * densT) * sr));
    const float densRel = std::exp(-1.0f / ((0.03f + 0.27f * densT) * sr));
    const float densSm = std::exp(-1.0f / (0.002f * sr));
    const bool eqColorOn = P("eqColor") > 0.5f;

    // TUBE-5 EQ (después del DENSITY, antes del OPTO)
    const bool vtOn = P("vtOn") > 0.5f;
    float vtGainIn = 1.0f;
    if (vtOn)
    {
        static const float lcF[4] = { 30.0f, 40.0f, 100.0f, 400.0f };
        static const float lbF[5] = { 20.0f, 40.0f, 60.0f, 100.0f, 140.0f };
        static const float mF[8] = { 200.0f, 300.0f, 400.0f, 500.0f, 600.0f, 700.0f, 1500.0f, 3000.0f };
        static const float hbF[6] = { 4000.0f, 5000.0f, 8000.0f, 10000.0f, 12000.0f, 16000.0f };
        static const float hcF[4] = { 1700.0f, 4000.0f, 10000.0f, 28000.0f };
        auto idx = [&](const char* id, int n) { return juce::jlimit(0, n - 1, juce::roundToInt(P(id))); };
        const float vv[11] = { lcF[idx("vtLoCutF", 4)], P("vtLoCut"), lbF[idx("vtLoBoostF", 5)], P("vtLoBoost"),
                               mF[idx("vtMidF", 8)], P("vtMid"), hbF[idx("vtHiBoostF", 6)], P("vtHiBoost"), P("vtHfQ"),
                               hcF[idx("vtHiCutF", 4)], P("vtHiCut") };
        updateVt(vv);
        vtGainIn = juce::Decibels::decibelsToGain(P("vtIn"));
    }
    const float duckAmt = P("delayDuck") * 0.01f;
    const float duckDet = std::exp(-1.0f / (0.05f * sr));
    const float duckAtk = std::exp(-1.0f / (0.015f * sr));
    const float duckRel = std::exp(-1.0f / (0.25f * sr));

    // EQ tipo Pultec: va antes de los efectos (delay y reverb)
    const bool pultOn = P("pultOn") > 0.5f;
    if (pultOn)
        updatePultec(orvdsp::pultecSettings(juce::roundToInt(P("pultLowFreq")), P("pultLowBoost"), P("pultLowAtten"),
                                            juce::roundToInt(P("pultHiFreq")), P("pultHiBoost"), P("pultHiBw"),
                                            juce::roundToInt(P("pultAttFreq")), P("pultHiAtten")));

    // SFX: capas combinables, cada una con su propio volumen (MIX)
    const bool sfxActive = P("sfxOn") > 0.5f;
    const bool sfxDryOn = P("sfxDry") > 0.5f;
    auto layerMix = [&](const char* id, const char* mixId, float scale) { return P(id) > 0.5f ? P(mixId) * scale : 0.0f; };
    const float mxDouble = layerMix("sfxDouble", "sfxDoubleMix", 1.2f);
    const float mxChorus = layerMix("sfxChorus", "sfxChorusMix", 1.2f);
    const float mxWide   = layerMix("sfxWide", "sfxWideMix", 1.2f);
    const float mxSlap   = layerMix("sfxSlap", "sfxSlapMix", 1.2f);
    const float mxLofi   = layerMix("sfxLofi", "sfxLofiMix", 1.0f);
    const float mxRadio  = layerMix("sfxRadio", "sfxRadioMix", 1.4f);
    const float mxTape   = layerMix("sfxTape", "sfxTapeMix", 1.0f);
    const float sfxW = P("sfxP2"), sfxM = P("sfxP3"), sfxT = P("sfxTone");
    const float twoPiF = juce::MathConstants<float>::twoPi;
    const float lfoRate = 0.15f + sfxM * 2.0f;
    const float sfxLfoInc[4] = { twoPiF * lfoRate / sr, twoPiF * lfoRate * 0.77f / sr, twoPiF * lfoRate * 1.13f / sr, twoPiF * lfoRate * 0.61f / sr };
    const float sfxLpA = std::exp(-twoPiF * juce::jmin(1500.0f * std::pow(13.0f, sfxT), 0.45f * sr) / sr);
    const float sfxHpA = std::exp(-twoPiF * 120.0f / sr);
    const float radHpA = std::exp(-twoPiF * 380.0f / sr);
    const float radEnvRel = std::exp(-1.0f / (0.090f * sr));
    const float radLpA = std::exp(-twoPiF * 3600.0f / sr);
    const float radLp2A = std::exp(-twoPiF * 4500.0f / sr);
    const float tapeLpA = std::exp(-twoPiF * juce::jmin(11000.0f, 0.45f * sr) / sr);
    const float sfxWetSum = mxDouble + mxChorus + mxWide + mxSlap + mxLofi + mxRadio;
    const bool anySfx = sfxWetSum > 0.0005f || mxTape > 0.0005f;
    const float sfxSq = mxDouble * mxDouble + mxChorus * mxChorus + mxWide * mxWide + mxSlap * mxSlap + mxLofi * mxLofi + mxRadio * mxRadio;
    const float sfxNorm = sfxDryOn ? 1.0f / std::sqrt(1.0f + 0.4f * sfxSq) : 1.0f;
    const int lofiStep = juce::jmax(1, juce::roundToInt(sr / 11000.0f));

    // tono del delay: LOW CUT y HIGH CUT (se aplican a cada repetición, así se van oscureciendo)
    const float dLowHz = P("delayLow"), dHighHz = P("delayHigh");
    const bool dLowOn = dLowHz > 24.0f, dHighOn = dHighHz < 19500.0f;
    const float dLowA = std::exp(-juce::MathConstants<float>::twoPi * dLowHz / sr);
    const float dHighA = std::exp(-juce::MathConstants<float>::twoPi * juce::jmin(dHighHz, 0.45f * sr) / sr);

    // delay
    const int dType = juce::jlimit(0, 3, juce::roundToInt(P("delayType")));
    const bool delayActive = P("delayOn") > 0.5f;
    float delayMs = P("delayTime");
    if (P("delaySync") > 0.5f)
    {
        double bpm = 120.0;
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
                if (auto b = pos->getBpm())
                    if (*b > 20.0) bpm = *b;
        // largo de cada nota en negras: 1/1, 1/2, 1/2D, 1/2T, 1/4, 1/4D, 1/4T, 1/8, 1/8D, 1/8T, 1/16, 1/16D, 1/16T, 1/32
        static const float beats[14] = { 4.0f, 2.0f, 3.0f, 4.0f / 3.0f, 1.0f, 1.5f, 2.0f / 3.0f,
                                         0.5f, 0.75f, 1.0f / 3.0f, 0.25f, 0.375f, 1.0f / 6.0f, 0.125f };
        delayMs = (float) (beats[juce::jlimit(0, 13, juce::roundToInt(P("delayDiv")))] * 60000.0 / bpm);
    }
    const float delaySamples = juce::jlimit(1.0f, (float) (delaySize - 4), delayMs * 0.001f * sr);
    const float dFb = juce::jmin(0.92f, P("delayFeedback"));
    const float dMix = P("delayMix");
    // el delay se suma a la voz; se compensa para que el volumen total no suba al subir el MIX
    const float dWet = dMix * 0.7f;
    const float dNorm = 1.0f / std::sqrt(1.0f + dWet * dWet / juce::jmax(0.05f, 1.0f - dFb * dFb));
    const float lpCutoff = dType == 0 ? 3200.0f : 5000.0f;
    const float lpA = std::exp(-twoPi * lpCutoff / sr);
    const float lfoInc = twoPi * 0.7f / sr;
    const float kFast = 1.0f - std::exp(-1.0f / (0.02f * sr));   // suavizado de MIX y FEEDBACK (20 ms)
    const float kTime = 1.0f - std::exp(-1.0f / (0.08f * sr));   // suavizado del tiempo (80 ms)

    uint32_t specW = spectrumWrite.load(std::memory_order_relaxed);
    float* data[2] = { buffer.getWritePointer(0), numCh > 1 ? buffer.getWritePointer(1) : nullptr };
    float maxGr1176 = 0.0f, maxGrLA = 0.0f, maxGrDeess = 0.0f;
    float inPk[2] = { 0.0f, 0.0f };

    const bool capOn = capState.load(std::memory_order_acquire) == 1;
    int capW = capPos.load();
    int liveW = livePos.load(std::memory_order_relaxed);
    for (int n = 0; n < numSamples; ++n)
    {
        float s[2] = { 0.0f, 0.0f };
        float rawNow[2] = { 0.0f, 0.0f };
        for (int c = 0; c < numCh; ++c)
        {
            rawNow[c] = data[c][n] * inGainLin;                       // señal "de ahora" (la ve el detector del gate)
            const float delayed = laBuf[c][(size_t) laPos];           // la misma señal, 2 ms después
            laBuf[c][(size_t) laPos] = data[c][n];
            dryBuf.getWritePointer(c)[n] = delayed;                   // seca y alineada, para el BYPASS total
            s[c] = delayed * inGainLin;
            inPk[c] = juce::jmax(inPk[c], std::abs(s[c]));
        }
        if (++laPos >= laLen) laPos = 0;
        if (capOn && capW < capLen) capBuf[(size_t) capW++] = numCh > 1 ? 0.5f * (s[0] + s[1]) : s[0];
        liveBuf[liveW] = numCh > 1 ? 0.5f * (s[0] + s[1]) : s[0];
        if (++liveW >= liveN) liveW = 0;

        // noise gate
        if (gateActive)
        {
            float pk = std::abs(rawNow[0]);
            if (numCh > 1) pk = juce::jmax(pk, std::abs(rawNow[1]));
            gateEnv = juce::jmax(pk, gateEnv * detRel);
            const float lv = juce::Decibels::gainToDecibels(gateEnv, -120.0f);
            if (lv > gateThr) { gateOpen = true; gateHold = holdSamples; }
            else if (gateHold > 0) --gateHold;
            else gateOpen = false;
            const float target = gateOpen ? 1.0f : 0.001f;
            const float coeff = target > gateGain ? atkG : relG;
            gateGain = target + coeff * (gateGain - target);
            for (int c = 0; c < numCh; ++c) s[c] *= gateGain;
        }
        else gateGain = 1.0f;

        // EQ
        if (soloIdx >= 0)
            for (int c = 0; c < numCh; ++c) eqSoloBuf[c][(size_t) n] = soloF[c].processSample(s[c]);
        for (int c = 0; c < numCh; ++c)
        {
            float x = s[c];
            if (hpfOn) { x = hpf[c].processSample(x); for (int k = 0; k < hpfStages - 1; ++k) x = hpfX[c][k].processSample(x); }
            for (int b = 0; b < 8; ++b) x = bandF[c][b].processSample(x);
            if (lpfOn) { x = lpf[c].processSample(x); for (int k = 0; k < lpfStages - 1; ++k) x = lpfX[c][k].processSample(x); }
            if (eqColorOn)   // color tipo consola: saturación muy suave (ADAA) que da cuerpo y pegada
            {
                if (hq) { float xd; const float y = osColor[c].process(x, [](float v) { return std::tanh(v * 1.5f) / 1.5f; }, xd); x = 0.75f * xd + 0.25f * y; }
                else x = 0.75f * x + 0.25f * adaaColor[c].process(x * 1.5f) / 1.5f;
            }
            s[c] = x;
        }
        spectrumFifo[specW & 4095u] = numCh > 1 ? 0.5f * (s[0] + s[1]) : s[0];
        ++specW;

        if (deessOn)
        {
            float b[2] = { 0.0f, 0.0f };
            float pk = 0.0f, lowPk = 0.0f;
            for (int c = 0; c < numCh; ++c)
            {
                b[c] = deessBand[c].processSample(s[c]);
                pk = juce::jmax(pk, std::abs(b[c]));
                // referencia "cuerpo de la voz": lo que hay por debajo de la banda de las eses
                dsLow[c][0] = (1.0f - dsLowA) * s[c] + dsLowA * dsLow[c][0];
                dsLow[c][1] = (1.0f - dsLowA) * dsLow[c][0] + dsLowA * dsLow[c][1];
                lowPk = juce::jmax(lowPk, std::abs(dsLow[c][1]));
            }
            deessEnv = juce::jmax(pk, deessEnv * deessDet);
            deessLowEnv = juce::jmax(lowPk, deessLowEnv * deessDet);
            // ¿es una "S"? Una ese tiene mucha energía en la banda y casi nada abajo; una vocal o un golpe de graves, al revés.
            const float relDb = juce::Decibels::gainToDecibels(pk, -120.0f) - juce::Decibels::gainToDecibels(deessLowEnv, -120.0f);
            const float sibT = juce::jlimit(0.0f, 1.0f, (relDb + 10.0f) / 8.0f);
            sibSm = sibT + (sibT > sibSm ? sibAtk : sibRel) * (sibSm - sibT);
            if (listening)   // SOLO: únicamente las eses que se están atacando
                for (int c = 0; c < numCh; ++c) listenBuf[c][(size_t) n] = b[c] * sibSm * (deessEnv > deessGateLin ? 1.0f : 0.0f);
            const float over = juce::Decibels::gainToDecibels(deessEnv, -120.0f) - deessThr;
            const float target = over > 0.0f ? juce::jmin(15.0f, over * (1.0f - 1.0f / 6.0f)) * sibSm : 0.0f;
            const float coeff = target > deessState ? deessAtk : deessRel;
            deessState = target + coeff * (deessState - target);
            const float gain = juce::Decibels::decibelsToGain(-deessState);
            if (deessWide)
            {
                const float gw = juce::Decibels::decibelsToGain(-deessState * 0.7f);
                for (int c = 0; c < numCh; ++c) s[c] *= gw;
            }
            else
                for (int c = 0; c < numCh; ++c) s[c] -= b[c] * (1.0f - gain);
            maxGrDeess = juce::jmax(maxGrDeess, deessState);
        }
        else { deessState = 0.0f; deessEnv = 0.0f; }

        if (sslOn)
        {
            float pk = std::abs(s[0]);
            if (numCh > 1) pk = juce::jmax(pk, std::abs(s[1]));
            sslEnv = juce::jmax(pk, sslEnv * 0.9990f);   // detector de picos con caída corta (suaviza el rizado)
            const float over = juce::Decibels::gainToDecibels(sslEnv, -100.0f) - sslThr;
            float target = 0.0f;
            const float knee = 4.0f;
            if (2.0f * over > knee) target = over * sslSlope;
            else if (2.0f * over > -knee) { const float t = over + knee * 0.5f; target = sslSlope * t * t / (2.0f * knee); }
            const float relC = target < sslState ? (sslAuto ? sslRelC : sslRelC) : sslAtkC;
            sslF = target + (target > sslF ? sslAtkC : relC) * (sslF - target);
            if (sslAuto) sslS = target + (target > sslS ? sslAtkC : sslRelSlowC) * (sslS - target);
            sslState = sslAuto ? juce::jmax(sslF, 0.6f * sslS) : sslF;   // AUTO: rápido en picos, lento si comprime sostenido
            const float gain = juce::Decibels::decibelsToGain(-sslState);
            for (int c = 0; c < numCh; ++c)
            {
                const float wet = s[c] * gain * sslMakeupG;
                s[c] = s[c] * (1.0f - sslMixV) + wet * sslMixV;
            }
            maxGrSSL = juce::jmax(maxGrSSL, sslState);
        }
        else { sslState = 0.0f; sslF = 0.0f; sslS = 0.0f; sslEnv = 0.0f; }

        if (c76On)
        {
            float pk = std::abs(s[0]);
            if (numCh > 1) pk = juce::jmax(pk, std::abs(s[1]));
            const float over = juce::Decibels::gainToDecibels(pk, -100.0f) - thr1176;
            // la relación efectiva sube un poco cuanto más comprime (como el FET real)
            const float rEff = ratio1176 * (1.0f + 0.03f * state1176);
            const float slope = 1.0f - 1.0f / rEff;
            float target = 0.0f;
            if (2.0f * over > knee1176)
                target = over * slope;
            else if (2.0f * over > -knee1176)
            {
                const float t = over + knee1176 * 0.5f;
                target = slope * t * t / (2.0f * knee1176);
            }
            stF1176 = target + (target > stF1176 ? atkF1176 : relF1176) * (stF1176 - target);
            stS1176 = target + (target > stS1176 ? atkS1176 : relS1176) * (stS1176 - target);
            // picos cortos: suelta rápido; compresión sostenida: suelta lento
            state1176 = juce::jmax(stF1176, stS1176);
            const float gain = juce::Decibels::decibelsToGain(-state1176 + out1176Db);
            const float depth = juce::jlimit(0.0f, 1.0f, state1176 / 12.0f);
            const float gritMix = (0.05f + 0.10f * depth) * (all1176 ? 1.8f : 1.0f);
            for (int c = 0; c < numCh; ++c)
            {
                const float x = s[c] * gain;
                if (hq) { float xd; const float y = osFet[c].process(x, [](float v) { return 0.5f * std::tanh(2.0f * v); }, xd); s[c] = xd + gritMix * (y - xd); }
                else s[c] = x + gritMix * (0.5f * adaaFet[c].process(2.0f * x) - x);   // saturación suave de armónicos
            }
            maxGr1176 = juce::jmax(maxGr1176, state1176);
        }
        else state1176 = stF1176 = stS1176 = 0.0f;

        if (pultOn)
        {
            for (int c = 0; c < numCh; ++c)
            {
                float x = s[c];
                x = pLowB[c].processSample(x);
                x = pLowA[c].processSample(x);
                x = pHiB[c].processSample(x);
                x = pHiA[c].processSample(x);
                s[c] = x;
            }
        }

        if (densOn)
        {
            float b[3][2] = {};
            for (int c = 0; c < numCh; ++c)
            {
                const float lo = dLp1.processSample(c, s[c]);
                const float hi = dHp1.processSample(c, s[c]);
                b[0][c] = dAp2.processSample(c, lo);
                b[1][c] = dLp2.processSample(c, hi);
                b[2][c] = dHp2.processSample(c, hi);
            }
            float wet[2] = { 0.0f, 0.0f };
            for (int k = 0; k < 3; ++k)
            {
                const float pk = juce::jmax(std::abs(b[k][0]), std::abs(b[k][1]));
                dEnv[k] = pk + (pk > dEnv[k] ? densAtk : densRel) * (dEnv[k] - pk);
                const float lv = juce::Decibels::gainToDecibels(dEnv[k], -120.0f);
                float g = 0.0f;
                const float lvT = lv - densThr;                                                       // THRESHOLD mueve los dos umbrales
                if (lvT > -18.0f)       g = -(lvT + 18.0f) * 0.75f;                                  // baja lo fuerte (4:1)
                else if (lvT > -70.0f)  g = juce::jmin(18.0f, (-34.0f - lvT) * 0.66f);               // sube lo suave (3:1)
                if (lv < -55.0f) g *= juce::jlimit(0.0f, 1.0f, (lv + 70.0f) / 15.0f);                // no levanta el ruido de fondo
                g = juce::jlimit(-18.0f, 18.0f, g);
                g *= (g < 0.0f ? densDown : densUp);
                dGainDb[k] = g + densSm * (dGainDb[k] - g);
                const float gl = juce::Decibels::decibelsToGain(dGainDb[k] * densDepth);
                for (int c = 0; c < numCh; ++c) wet[c] += b[k][c] * gl * densBandG[k] * densOutG;
            }
            for (int c = 0; c < numCh; ++c) s[c] = s[c] * (1.0f - densMix) + wet[c] * densMix;
        }
        else { for (auto& v : dGainDb) v = 0.0f; for (auto& v : dEnv) v = 0.0f; }

        if (vtOn)
        {
            for (int c = 0; c < numCh; ++c)
            {
                // válvula: más INPUT LEVEL = más calor (saturación suave con armónicos pares, ADAA)
                float x = s[c] * vtGainIn;
                if (hq) { float xd; x = osVt[c].process(x, [](float v) { return (std::tanh(v * 1.2f + 0.12f) - 0.11943f) / 1.2f; }, xd); }
                else x = (adaaVt[c].process(x * 1.2f + 0.12f) - 0.11943f) / 1.2f;
                // acople de corriente alterna (como el equipo real): saca el continuo y los infragraves que genera la válvula
                vtDc[c][0] += vtDcA * (x - vtDc[c][0]); x -= vtDc[c][0];
                vtDc[c][1] += vtDcA * (x - vtDc[c][1]); x -= vtDc[c][1];
                x = vtLoCut[c].processSample(x);
                x = vtLoBoost[c].processSample(x);
                x = vtMid[c].processSample(x);
                x = vtHiBoost[c].processSample(x);
                x = vtHiCut[c].processSample(x);
                s[c] = x;
            }
        }

        if (laOn)
        {
            // detector tipo "celda óptica": promedio de la energía (~12 ms), no el pico de cada onda.
            // Así el compresor no sigue cada ciclo de los graves (evita distorsión y ruido grave raro).
            float e2 = s[0] * s[0];
            if (numCh > 1) e2 = juce::jmax(e2, s[1] * s[1]);
            laMs += laDetK * (e2 - laMs);
            const float pk = std::sqrt(laMs) * 1.4142f;
            const float over = juce::Decibels::gainToDecibels(pk, -100.0f) - thrLA;
            float target = 0.0f;
            if (2.0f * over > kneeLA)
                target = over * slopeLA;
            else if (2.0f * over > -kneeLA)
            {
                const float t = over + kneeLA * 0.5f;
                target = slopeLA * t * t / (2.0f * kneeLA);
            }
            float coeff = atkLA;
            if (target <= stateLA)
            {
                const float depth = juce::jlimit(0.0f, 1.0f, stateLA / 10.0f);
                coeff = relSlowLA + (relFastLA - relSlowLA) * depth;
            }
            stateLA = target + coeff * (stateLA - target);
            const float gain = juce::Decibels::decibelsToGain(-stateLA + makeupLA);
            for (int c = 0; c < numCh; ++c) s[c] *= gain;
            maxGrLA = juce::jmax(maxGrLA, stateLA);
        }
        else stateLA = 0.0f;

        // SFX: efectos EN CADENA, en el orden del panel: DOUBLE > CHORUS > WIDE > SLAP > LO-FI > RADIO > TAPE
        // (lo que sale de un efecto entra al siguiente: si prendés DOUBLE y RADIO, el doble suena a radio)
        if (sfxActive && (anySfx || ! sfxDryOn))
        {
            float x[2] = { s[0], numCh > 1 ? s[1] : s[0] };
            bool dropDry = ! sfxDryOn;   // ORIGINAL apagado: la voz sin tocar no pasa; sigue solo lo que generan los efectos
            auto stageIn = [&](int st)
            {
                sfxBuf[st * 3][(size_t) sfxWrite] = x[0];
                sfxBuf[st * 3 + 1][(size_t) sfxWrite] = x[1];
                sfxBuf[st * 3 + 2][(size_t) sfxWrite] = 0.5f * (x[0] + x[1]);
            };
            auto tap = [&](int st, int ch, float delaySmp)
            {
                float rp = (float) sfxWrite - juce::jlimit(1.0f, (float) (sfxSize - 3), delaySmp);
                if (rp < 0.0f) rp += (float) sfxSize;
                int i0 = (int) rp; if (i0 >= sfxSize) i0 -= sfxSize; if (i0 < 0) i0 = 0;
                const int i1 = (i0 + 1) % sfxSize;
                const float fr = juce::jlimit(0.0f, 1.0f, rp - (float) i0);
                auto& b = sfxBuf[st * 3 + ch];
                return b[(size_t) i0] * (1.0f - fr) + b[(size_t) i1] * fr;
            };
            float wet[2] = { 0.0f, 0.0f };
            auto addPan = [&](float v, float pan, float gain)
            {
                if (numCh > 1)
                {
                    const float th = (juce::jlimit(-1.0f, 1.0f, pan) + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
                    wet[0] += v * gain * std::cos(th);
                    wet[1] += v * gain * std::sin(th);
                }
                else wet[0] += v * gain * 0.7071f;
            };
            // cierra una etapa que AGREGA voces: las copias pierden graves y se oscurecen con TONE, y se suman a lo que venía
            auto finishAdd = [&](int st, float sq)
            {
                for (int c = 0; c < 2; ++c)
                {
                    sfxHp[st][c] = (1.0f - sfxHpA) * wet[c] + sfxHpA * sfxHp[st][c];
                    const float w = wet[c] - sfxHp[st][c];
                    sfxLp[st][c] = (1.0f - sfxLpA) * w + sfxLpA * sfxLp[st][c];
                    sfxLp2[st][c] = (1.0f - sfxLpA) * sfxLp[st][c] + sfxLpA * sfxLp2[st][c];
                    wet[c] = sfxLp2[st][c];
                }
                const float nrm = dropDry ? 1.0f : 1.0f / std::sqrt(1.0f + 0.4f * sq);
                for (int c = 0; c < 2; ++c) x[c] = ((dropDry ? 0.0f : x[c]) + wet[c]) * nrm;
                dropDry = false;
                wet[0] = wet[1] = 0.0f;
            };
            auto blend = [&](int c, float proc, float m) { return (dropDry ? 0.0f : x[c] * (1.0f - m)) + proc * m; };

            if (mxDouble > 0.0f)      // doubler: dos copias apenas desfasadas que "respiran", abiertas a los costados
            {
                stageIn(0);
                const float depth = (0.0010f + 0.0030f * sfxM) * sr;
                for (int i = 0; i < 3; ++i)
                {
                    sfxSeed = sfxSeed * 1664525u + 1013904223u;
                    const float nz = (float) (sfxSeed >> 8) / 8388608.0f - 1.0f;
                    sfxWn[i] += 0.00004f * (nz * 3.0f - sfxWn[i]);
                }
                const float dA = tap(0, 2, 0.019f * sr + depth * (0.6f * std::sin(sfxPh[0]) + 2.0f * sfxWn[0]));
                const float dB = tap(0, 2, 0.027f * sr + depth * (0.6f * std::sin(sfxPh[1]) + 2.0f * sfxWn[1]));
                sfxDblLp[0] += 0.62f * (dA - sfxDblLp[0]);
                sfxDblLp[1] += 0.48f * (dB - sfxDblLp[1]);
                addPan(sfxDblLp[0], -sfxW, mxDouble);
                addPan(sfxDblLp[1], sfxW, mxDouble * 0.92f);
                finishAdd(0, mxDouble * mxDouble * 1.85f);
            }
            if (mxChorus > 0.0f)      // chorus: tres voces moduladas
            {
                stageIn(1);
                if (mxDouble <= 0.0f)
                    for (int i = 0; i < 3; ++i)
                    {
                        sfxSeed = sfxSeed * 1664525u + 1013904223u;
                        sfxWn[i] += 0.00004f * (((float) (sfxSeed >> 8) / 8388608.0f - 1.0f) * 3.0f - sfxWn[i]);
                    }
                const float depth = (0.0010f + 0.0040f * sfxM) * sr;
                for (int i = 0; i < 3; ++i)
                    addPan(tap(1, 2, 0.013f * sr + depth * (std::sin(sfxPh[i] + (float) i * 2.094f) + 1.2f * sfxWn[i])), ((float) i - 1.0f) * sfxW, mxChorus * 0.85f);
                finishAdd(1, mxChorus * mxChorus * 2.2f);
            }
            if (mxWide > 0.0f)        // widener: copias cruzadas retrasadas unos ms
            {
                stageIn(2);
                addPan(tap(2, 1, 0.011f * sr), -sfxW, mxWide * 0.85f);
                addPan(tap(2, 0, 0.017f * sr), sfxW, mxWide * 0.85f);
                finishAdd(2, mxWide * mxWide * 1.45f);
            }
            if (mxSlap > 0.0f)
            {
                stageIn(3);
                addPan(tap(3, 2, 0.085f * sr), 0.3f * sfxW, mxSlap * 0.8f);
                finishAdd(3, mxSlap * mxSlap * 0.64f);
            }
            if (mxLofi > 0.0f)        // lo-fi: baja la resolución (se mezcla con lo que venga de antes)
            {
                if (++lofiCount >= lofiStep) { lofiCount = 0; lofiHold[0] = std::round(x[0] * 96.0f) / 96.0f; lofiHold[1] = std::round(x[1] * 96.0f) / 96.0f; }
                const float m = juce::jmin(1.0f, mxLofi);
                const float y0 = blend(0, lofiHold[0], m), y1 = blend(1, lofiHold[1], m);
                x[0] = y0; x[1] = y1; dropDry = false;
            }
            if (mxRadio > 0.0f)       // radio saturada (estilo Travis): banda angosta, muy comprimida y rota por dos etapas de distorsión
            {
                const float m = juce::jmin(1.0f, mxRadio * 0.8f);
                float rv[2] = { 0.0f, 0.0f };
                for (int c = 0; c < (numCh > 1 ? 2 : 1); ++c)
                {
                    float r = x[c];
                    radioHp[c][0] = (1.0f - radHpA) * r + radHpA * radioHp[c][0];
                    r -= radioHp[c][0];
                    radioHp[c][1] = (1.0f - radHpA) * r + radHpA * radioHp[c][1];
                    r -= radioHp[c][1];
                    // compresión brutal: la voz llega siempre fuerte y pegada a la distorsión
                    radioEnv[c] = juce::jmax(std::abs(r), radioEnv[c] * radEnvRel);
                    r *= juce::jmin(24.0f, 0.22f / (radioEnv[c] + 0.004f));
                    // etapa 1: saturación asimétrica (arma armónicos pares, suena "sucio")
                    float d1 = adaaRadio[c].process(r * 5.0f + 0.35f);
                    radioDc[c] += 0.0005f * (d1 - radioDc[c]);
                    d1 -= radioDc[c];
                    radioLp[c][0] = (1.0f - radLpA) * d1 + radLpA * radioLp[c][0];
                    radioLp[c][1] = (1.0f - radLpA) * radioLp[c][0] + radLpA * radioLp[c][1];
                    // etapa 2: segundo golpe de distorsión, casi recorte
                    const float d2 = adaaRadio2[c].process(radioLp[c][1] * 4.0f) * 0.5f;
                    radioLp[c][2] = (1.0f - radLp2A) * d2 + radLp2A * radioLp[c][2];
                    rv[c] = radioLp[c][2] * 1.6f;
                }
                if (numCh < 2) rv[1] = rv[0];
                const float y0 = blend(0, rv[0], m), y1 = blend(1, rv[1], m);
                x[0] = y0; x[1] = y1; dropDry = false;
            }
            if (dropDry) { x[0] = x[1] = 0.0f; }   // ORIGINAL apagado y ningún efecto activo

            for (int c = 0; c < numCh; ++c)
            {
                float y = x[c];
                if (mxTape > 0.0f)   // cinta: saturación en paralelo, cuanto más MIX más calentita
                {
                    const float k = 1.0f + 5.0f * mxTape;
                    float sat;
                    if (hq) { float yd; sat = osTape[c].process(y, [k](float v) { return std::tanh(v * k) / k; }, yd); y = yd; }
                    else sat = adaaTape[c].process(y * k) / k;
                    tapeLp[c] = (1.0f - tapeLpA) * sat + tapeLpA * tapeLp[c];
                    y = y * (1.0f - mxTape) + tapeLp[c] * mxTape;
                }
                s[c] = y;
            }
            for (int i = 0; i < 4; ++i)
            {
                sfxPh[i] += sfxLfoInc[i];
                if (sfxPh[i] > twoPiF) sfxPh[i] -= twoPiF;
            }
            if (++sfxWrite >= sfxSize) sfxWrite = 0;
        }
        else if (sfxActive || sfxSize > 0)
        {
            // sin efecto: la memoria se mantiene limpia para que al subir un MIX no aparezcan restos
            for (auto& b : sfxBuf) b[(size_t) sfxWrite] = 0.0f;
            if (++sfxWrite >= sfxSize) sfxWrite = 0;
        }

        // delay (en paralelo: la señal seca no cambia)
        if (! delayActive)
        {
            for (int c = 0; c < numCh; ++c) { delayBuf[c][(size_t) delayWrite] = 0.0f; fbLp[c] = 0.0f; }
            dWetSm = 0.0f; dNormSm = 1.0f; dFbSm = 0.0f; dTimeSm = -1.0f; duckEnv = 0.0f; duckGain = 1.0f;
            adaaDly[0].reset(); adaaDly[1].reset();
            for (auto& e : dEq) for (auto& v : e) v = 0.0f;
            if (++delayWrite >= delaySize) delayWrite = 0;
        }
        else
        {
            const float wow = dType == 0 ? std::sin(lfoPhase) * 0.0007f * sr : 0.0f;   // tape: oscilación leve
            lfoPhase += lfoInc;
            if (lfoPhase > twoPi) lfoPhase -= twoPi;
            if (dTimeSm < 0.0f) { dTimeSm = delaySamples; dWetSm = dWet; dNormSm = dNorm; dFbSm = dFb; }
            dTimeSm += kTime * (delaySamples - dTimeSm);
            dWetSm += kFast * (dWet - dWetSm);
            dNormSm += kFast * (dNorm - dNormSm);
            dFbSm += kFast * (dFb - dFbSm);
            const float ds = juce::jlimit(1.0f, (float) (delaySize - 3), dTimeSm + wow);
            float rp = (float) delayWrite - ds;
            if (rp < 0.0f) rp += (float) delaySize;
            int i0 = (int) rp;
            if (i0 >= delaySize) i0 -= delaySize;   // el redondeo de float podía dar justo el tamaño: lectura fuera de rango
            if (i0 < 0) i0 = 0;
            const int i1 = (i0 + 1) % delaySize;
            const float fr = juce::jlimit(0.0f, 1.0f, rp - (float) i0);

            float d[2] = { 0.0f, 0.0f }, fb[2] = { 0.0f, 0.0f };
            for (int c = 0; c < numCh; ++c)
            {
                d[c] = delayBuf[c][(size_t) i0] * (1.0f - fr) + delayBuf[c][(size_t) i1] * fr;
                if (dLowOn)    // high-pass = señal menos su pasa-bajos (dos etapas)
                {
                    dEq[c][0] = (1.0f - dLowA) * d[c] + dLowA * dEq[c][0];
                    float h1 = d[c] - dEq[c][0];
                    dEq[c][1] = (1.0f - dLowA) * h1 + dLowA * dEq[c][1];
                    d[c] = h1 - dEq[c][1];
                }
                if (dHighOn)
                {
                    dEq[c][2] = (1.0f - dHighA) * d[c] + dHighA * dEq[c][2];
                    dEq[c][3] = (1.0f - dHighA) * dEq[c][2] + dHighA * dEq[c][3];
                    d[c] = dEq[c][3];
                }
                float f = d[c];
                if (dType != 2)   // tape y analog oscurecen cada repetición
                {
                    fbLp[c] = (1.0f - lpA) * f + lpA * fbLp[c];
                    f = fbLp[c];
                }
                if (dType == 1) f = std::tanh(f * 1.4f) / 1.4f;
                else if (dType == 0)
                {
                    if (hq) { float fd; f = osDly[c].process(f, [](float v) { return std::tanh(v * 1.6f) / 1.6f; }, fd); }
                    else f = adaaDly[c].process(f * 1.6f) / 1.6f;
                }   // cinta: cada repetición se satura un poco más
                fb[c] = f * dFbSm;
            }
            // lo que entra al delay se limita suavemente y se protege de valores inválidos:
            // evita que repeticiones acumuladas (feedback alto) distorsionen o exploten
            auto guard = [](float v) { return std::isfinite(v) ? std::tanh(v * 0.5f) * 2.0f : 0.0f; };
            if (dType == 3 && numCh > 1)   // ping-pong: rebota de izquierda a derecha
            {
                delayBuf[0][(size_t) delayWrite] = guard(0.5f * (s[0] + s[1]) + fb[1]);
                delayBuf[1][(size_t) delayWrite] = guard(fb[0]);
            }
            else
                for (int c = 0; c < numCh; ++c)
                    delayBuf[c][(size_t) delayWrite] = guard(s[c] + fb[c]);

            // ducking: el delay baja mientras cantás y sube en los silencios
            float duckTarget = 1.0f;
            if (duckAmt > 0.001f)
            {
                const float pkIn = juce::jmax(std::abs(s[0]), numCh > 1 ? std::abs(s[1]) : 0.0f);
                duckEnv = juce::jmax(pkIn, duckEnv * duckDet);
                const float lvD = juce::Decibels::gainToDecibels(duckEnv, -120.0f);
                duckTarget = 1.0f - duckAmt * 0.9f * juce::jlimit(0.0f, 1.0f, (lvD + 45.0f) / 25.0f);
            }
            duckGain = duckTarget + (duckTarget < duckGain ? duckAtk : duckRel) * (duckGain - duckTarget);
            for (int c = 0; c < numCh; ++c) s[c] = (s[c] + d[c] * dWetSm * duckGain) * dNormSm;
            if (++delayWrite >= delaySize) delayWrite = 0;
        }

        for (int c = 0; c < numCh; ++c) data[c][n] = s[c];
    }

    // reverb: cada tipo tiene su propio carácter (tamaño de cola, pre-delay, brillo y filtros).
    // Se procesa una copia 100 % húmeda y se mezcla a potencia constante: el volumen no sube con el MIX.
    const bool reverbActive = P("reverbOn") > 0.5f;
    const float reverbMix = P("reverbMix");
    if (! reverbActive)
    {
        if (reverbWasOn)
        {
            fdn.reset();
            for (auto& v : preBuf) std::fill(v.begin(), v.end(), 0.0f);
            for (int c = 0; c < 2; ++c) { wetHp[c].reset(); wetLp[c].reset(); revLo[c].reset(); revHi[c].reset(); }
        }
        revRamp = 0.0f; revDuckEnv = 0.0f; revDuckGain = 1.0f;
        reverbWasOn = false;
    }
    else
    {
        reverbWasOn = true;
        if (reverbMix > 0.001f)
        {
            struct RevType { float rtMin, rtMax, scMin, scMax, damp, diff, modMs, hp, lp, width, gain; };
            static const RevType types[4] = {
                { 0.8f, 4.5f, 0.8f, 1.4f, 9500.0f, 0.65f, 0.35f, 150.0f, 14000.0f, 1.0f, 1.0f },   // Plate: brillante y densa
                { 1.5f, 9.0f, 1.2f, 2.2f, 5500.0f, 0.70f, 0.50f, 100.0f,  9000.0f, 1.0f, 0.9f },   // Hall: enorme, cola larga
                { 0.25f, 1.3f, 0.5f, 0.9f, 4500.0f, 0.50f, 0.15f, 120.0f,  7000.0f, 0.7f, 1.1f },  // Room: chica y cálida
                { 0.12f, 0.6f, 0.5f, 0.75f, 7000.0f, 0.45f, 0.10f, 250.0f, 12000.0f, 1.0f, 1.2f } };// Ambience: reflexiones cortas
            const int type = juce::jlimit(0, 3, juce::roundToInt(P("reverbType")));
            const auto& t = types[type];
            const float size = P("reverbSize"), decay = P("reverbDecay");

            if (type != revTypeCache)
            {
                revTypeCache = type;
                auto hp = orvdsp::C::makeHighPass(currentSampleRate, t.hp, 0.7071f);
                auto lp = orvdsp::C::makeLowPass(currentSampleRate, juce::jmin(t.lp, (float) (0.45 * currentSampleRate)), 0.7071f);
                for (int c = 0; c < 2; ++c) { *wetHp[c].coefficients = *hp; *wetLp[c].coefficients = *lp; }
            }

            {
                const float rLo = P("reverbLow"), rHi = P("reverbHigh");
                revLoOn = rLo > 24.0f;  revHiOn = rHi < 19500.0f;
                auto lo = orvdsp::C::makeHighPass(currentSampleRate, juce::jmax(20.0f, rLo), 0.7071f);
                auto hi = orvdsp::C::makeLowPass(currentSampleRate, juce::jmin(rHi, (float) (0.45 * currentSampleRate)), 0.7071f);
                for (int c = 0; c < 2; ++c) { *revLo[c].coefficients = *lo; *revHi[c].coefficients = *hi; }
            }

            const float rt60 = t.rtMin * std::pow(t.rtMax / t.rtMin, decay);
            const float scale = t.scMin + (t.scMax - t.scMin) * size;
            fdn.set(scale, rt60, t.damp * (1.15f - 0.5f * size), t.modMs, t.diff);

            const float revDuckAmt = P("reverbDuck") * 0.01f;
            const float rDet = std::exp(-1.0f / (0.05f * sr)), rAtk = std::exp(-1.0f / (0.02f * sr)), rRel = std::exp(-1.0f / (0.35f * sr));
            const int preSize = (int) preBuf[0].size();
            const int pre = juce::jlimit(0, preSize - 2, (int) (P("reverbPre") * 0.001f * sr));
            const float dryG = std::cos(reverbMix * juce::MathConstants<float>::halfPi);
            const float wetG = std::sin(reverbMix * juce::MathConstants<float>::halfPi) * t.gain * 0.9f;
            for (int n = 0; n < numSamples; ++n)
            {
                const float xl = buffer.getSample(0, n), xr = buffer.getSample(numCh > 1 ? 1 : 0, n);
                int rd = preWrite - pre;
                if (rd < 0) rd += preSize;
                preBuf[0][(size_t) preWrite] = xl;
                preBuf[1][(size_t) preWrite] = xr;
                const float pl = preBuf[0][(size_t) rd], pr = preBuf[1][(size_t) rd];
                if (++preWrite >= preSize) preWrite = 0;

                revRamp = juce::jmin(1.0f, revRamp + 1.0f / (0.04f * (float) sr));   // entra en 40 ms
                float wl, wr;
                fdn.process(pl, pr, wl, wr);
                // ancho (Room más cerrada)
                const float mid = 0.5f * (wl + wr), side = 0.5f * (wl - wr) * t.width;
                wl = mid + side; wr = mid - side;

                float duckT = 1.0f;
                if (revDuckAmt > 0.001f)
                {
                    revDuckEnv = juce::jmax(juce::jmax(std::abs(xl), std::abs(xr)), revDuckEnv * rDet);
                    const float lvD = juce::Decibels::gainToDecibels(revDuckEnv, -120.0f);
                    duckT = 1.0f - revDuckAmt * 0.85f * juce::jlimit(0.0f, 1.0f, (lvD + 45.0f) / 25.0f);
                }
                revDuckGain = duckT + (duckT < revDuckGain ? rAtk : rRel) * (revDuckGain - duckT);

                for (int c = 0; c < numCh; ++c)
                {
                    float wv = c == 0 ? wl : wr;
                    if (! std::isfinite(wv)) { wv = 0.0f; fdn.reset(); }
                    wv = wetLp[c].processSample(wetHp[c].processSample(wv));
                    if (revLoOn) wv = revLo[c].processSample(wv);
                    if (revHiOn) wv = revHi[c].processSample(wv);
                    auto* d = buffer.getWritePointer(c);
                    d[n] = d[n] * dryG + wv * wetG * revDuckGain * revRamp;
                }
            }
        }
    }

    spectrumWrite.store(specW, std::memory_order_release);

    buffer.applyGain(juce::Decibels::decibelsToGain(P("output")));

    {
        const float kB = 1.0f - std::exp(-1.0f / (0.015f * sr));
        const float tgt = bypassed ? 0.0f : 1.0f;
        for (int n = 0; n < numSamples; ++n)
        {
            bypassMix += kB * (tgt - bypassMix);
            if (bypassMix > 0.9999f && tgt == 1.0f) { bypassMix = 1.0f; continue; }
            for (int c = 0; c < numCh; ++c)
            {
                float* d = buffer.getWritePointer(c);
                d[n] = d[n] * bypassMix + dryBuf.getReadPointer(c)[n] * (1.0f - bypassMix);
            }
        }
    }

    // SOLO de un punto del EQ
    if (soloIdx >= 0)
        for (int c = 0; c < numCh; ++c)
        {
            auto* d = buffer.getWritePointer(c);
            for (int n = 0; n < numSamples; ++n) d[n] = eqSoloBuf[c][(size_t) n];
        }

    // modo SOLO del de-esser: solo se escucha la banda que está vigilando
    if (listening)
        for (int c = 0; c < numCh; ++c)
        {
            auto* d = buffer.getWritePointer(c);
            for (int n = 0; n < numSamples; ++n) d[n] = listenBuf[c][(size_t) n] * 2.0f;
        }

    // modo DEMO (sin licencia): cada 15 segundos el audio se corta durante 1 segundo
    if (! licensing.isUnlocked())
    {
        const int64_t period = (int64_t) (15.0 * currentSampleRate), silent = (int64_t) (1.0 * currentSampleRate);
        const float kDemo = 1.0f - std::exp(-1.0f / (0.005f * (float) currentSampleRate));
        for (int n = 0; n < numSamples; ++n)
        {
            const bool mute = ((demoSamples + n) % period) >= period - silent;
            demoGain += kDemo * ((mute ? 0.0f : 1.0f) - demoGain);
            for (int c = 0; c < numCh; ++c) buffer.getWritePointer(c)[n] *= demoGain;
        }
        demoSamples += numSamples;
    }
    else demoGain = 1.0f;

    livePos.store(liveW, std::memory_order_release);
    if (capOn) { capPos.store(capW); if (capW >= capLen) capState.store(2, std::memory_order_release); }
    for (int c = 0; c < 2; ++c)
    {
        const float ip = inPk[numCh > 1 ? c : 0];
        const float op = buffer.getMagnitude(numCh > 1 ? c : 0, 0, numSamples);
        inPeak[c].store(juce::jmax(inPeak[c].load(), ip));
        outPeak[c].store(juce::jmax(outPeak[c].load(), op));
    }
    gr1176.store(juce::jmax(gr1176.load(), maxGr1176));
    grSSL.store(juce::jmax(grSSL.load(), maxGrSSL));
    for (int k = 0; k < 3; ++k) densAct[k].store(densOn ? dGainDb[k] : 0.0f);
    grLA2A.store(juce::jmax(grLA2A.load(), maxGrLA));
    grDeess.store(juce::jmax(grDeess.load(), maxGrDeess));
    grGate.store(juce::jmax(grGate.load(), P("gateBypass") > 0.5f ? 0.0f : juce::jlimit(0.0f, 60.0f, -juce::Decibels::gainToDecibels(gateGain, -60.0f))));
}

const std::vector<OhRightVoxAudioProcessor::FactoryPreset>& OhRightVoxAudioProcessor::factoryPresets()
{
    static const std::vector<FactoryPreset> presets = {
        { "Init", {} },
        { "Chain Referencia (vieja)", {
            { "gateThr", -45.0000f }, { "hpfOn", 1.0000f }, { "hpfFreq", 90.0000f }, { "eqLowFreq", 159.9171f }, { "eqLowGain", -5.6122f },
            { "eqLowQ", 0.7000f }, { "eqLoMidFreq", 400.0000f }, { "eqLoMidGain", -3.5937f }, { "eqLoMidQ", 1.0000f }, { "eqMidFreq", 750.0000f },
            { "eqMidGain", -5.7302f }, { "eqMidQ", 4.6000f }, { "eqHiMidFreq", 1700.0000f }, { "eqHiMidGain", -1.7976f }, { "eqPresFreq", 2500.0000f },
            { "eqPresGain", -3.5175f }, { "eqPresQ", 8.0000f }, { "eqHighFreq", 18000.0000f }, { "eqHighGain", 2.8210f }, { "deessOn", 1.0000f },
            { "deessAmount", 0.0000f }, { "deessFreq", 5500.0000f }, { "c76On", 1.0000f }, { "c76In", 60.7786f }, { "c76Out", 3.7325f },
            { "c76Atk", 0.4472f }, { "c76Rel", 111.5145f }, { "c76Ratio", 0.0000f }, { "laOn", 1.0000f }, { "laGain", 56.6534f },
            { "laPeak", 39.1887f }, { "laMode", 0.0000f }, { "pultOn", 1.0000f }, { "pultLowFreq", 3.0000f }, { "pultLowBoost", 0.0000f },
            { "pultLowAtten", 10.0000f }, { "pultHiFreq", 6.0000f }, { "pultHiBoost", 5.9356f }, { "pultHiBw", 10.0000f }, { "pultAttFreq", 1.0000f },
            { "pultHiAtten", 0.0000f }, { "densOn", 1.0000f }, { "densAmt", 0.0000f }, { "densSpeed", 1.0000f }, { "vtOn", 1.0000f },
            { "vtLoCutF", 2.0000f }, { "vtLoCut", 1.6000f }, { "vtLoBoostF", 4.0000f }, { "vtLoBoost", 0.0000f }, { "vtMidF", 0.0000f },
            { "vtMid", 2.0000f }, { "vtHiBoostF", 4.0000f }, { "vtHiBoost", 1.3060f }, { "vtHfQ", 0.6000f }, { "vtHiCutF", 1.0000f },
            { "vtHiCut", 0.0000f }, { "vtIn", 0.0000f }, { "output", -2.7458f }, { "gateBypass", 1.0000f }, { "hpfSlope", 2.0000f } } },
        { "LITHE", {
            { "gateThr", -45.0000f }, { "hpfOn", 1.0000f }, { "hpfFreq", 100.0000f }, { "eqLowFreq", 170.0000f },
            { "eqLowGain", 0.0000f }, { "eqLowQ", 0.7000f }, { "eqLoMidFreq", 400.0000f }, { "eqLoMidGain", 0.0000f },
            { "eqLoMidQ", 1.0000f }, { "eqMidFreq", 750.0000f }, { "eqMidGain", 0.0000f }, { "eqMidQ", 4.6000f },
            { "eqHiMidFreq", 1700.0000f }, { "eqHiMidGain", -4.4820f }, { "eqPresFreq", 2500.0000f }, { "eqPresGain", 0.0000f },
            { "eqPresQ", 8.0000f }, { "eqHighFreq", 4000.0000f }, { "eqHighGain", 0.0000f }, { "deessOn", 1.0000f },
            { "deessAmount", 0.0000f }, { "deessFreq", 5500.0000f }, { "c76On", 1.0000f }, { "c76In", 79.9414f },
            { "c76Out", 10.0000f }, { "c76Atk", 0.0200f }, { "c76Rel", 50.0000f }, { "c76Ratio", 0.0000f },
            { "laOn", 1.0000f }, { "laGain", 32.4494f }, { "laPeak", 43.7694f }, { "laMode", 0.0000f },
            { "pultOn", 1.0000f }, { "pultLowFreq", 3.0000f }, { "pultLowBoost", 0.0000f }, { "pultLowAtten", 0.0000f },
            { "pultHiFreq", 6.0000f }, { "pultHiBoost", 0.0000f }, { "pultHiBw", 10.0000f }, { "pultAttFreq", 1.0000f },
            { "pultHiAtten", 0.0000f }, { "densOn", 1.0000f }, { "densAmt", 14.2164f }, { "densSpeed", 1.0000f },
            { "vtOn", 1.0000f }, { "vtLoCutF", 2.0000f }, { "vtLoCut", 1.6000f }, { "vtLoBoostF", 4.0000f },
            { "vtLoBoost", 3.0000f }, { "vtMidF", 0.0000f }, { "vtMid", 2.0000f }, { "vtHiBoostF", 4.0000f },
            { "vtHiBoost", 2.9003f }, { "vtHfQ", 0.6000f }, { "vtHiCutF", 1.0000f }, { "vtHiCut", 0.0000f },
            { "vtIn", 0.0000f }, { "output", -2.1727f }, { "sfxOn", 1.0000f }, { "delayOn", 0.0000f },
            { "reverbOn", 1.0000f }, { "eqHiMidQ", 1.0000f }, { "eqHighQ", 0.7071f }, { "gateBypass", 1.0000f },
            { "hpfSlope", 1.0000f }, { "sfxDry", 1.0000f }, { "sfxWide", 0.0000f }, { "sfxWideMix", 1.0000f },
            { "sfxP2", 1.0000f }, { "reverbMix", 0.1200f }, { "reverbType", 0.0000f }, { "reverbSize", 0.4072f },
            { "reverbDecay", 0.6000f }, { "reverbPre", 20.0000f }, { "reverbLow", 200.0000f }, { "reverbHigh", 9000.0000f },
            { "sfxDouble", 1.0000f }, { "sfxChorus", 1.0000f }, { "sfxDoubleMix", 1.0000f }, { "sfxChorusMix", 1.0000f },
            { "sfxP3", 0.0000f } } },
        { "Chain Nueva (AGUA)", {
            { "gateThr", -45.0000f }, { "hpfOn", 1.0000f }, { "hpfFreq", 40.0000f }, { "eqLowFreq", 170.0000f },
            { "eqLowGain", 0.2243f }, { "eqLowQ", 0.7000f }, { "eqLoMidFreq", 400.0000f }, { "eqLoMidGain", -4.6676f },
            { "eqLoMidQ", 1.0000f }, { "eqMidFreq", 750.0000f }, { "eqMidGain", -2.0949f }, { "eqMidQ", 4.6000f },
            { "eqHiMidFreq", 1700.0000f }, { "eqHiMidGain", -0.0426f }, { "eqPresFreq", 2500.0000f }, { "eqPresGain", 2.6245f },
            { "eqPresQ", 8.0000f }, { "eqHighFreq", 18000.0000f }, { "eqHighGain", 8.0000f }, { "deessOn", 1.0000f },
            { "deessAmount", 14.5898f }, { "deessFreq", 5500.0000f }, { "c76On", 1.0000f }, { "c76In", 43.0900f },
            { "c76Out", 3.5466f }, { "c76Atk", 0.0200f }, { "c76Rel", 191.8325f }, { "c76Ratio", 0.0000f },
            { "laOn", 1.0000f }, { "laGain", 56.8059f }, { "laPeak", 55.3319f }, { "laMode", 0.0000f },
            { "pultOn", 1.0000f }, { "pultLowFreq", 3.0000f }, { "pultLowBoost", 0.0000f }, { "pultLowAtten", 10.0000f },
            { "pultHiFreq", 6.0000f }, { "pultHiBoost", 5.3688f }, { "pultHiBw", 10.0000f }, { "pultAttFreq", 1.0000f },
            { "pultHiAtten", 0.0000f }, { "densOn", 1.0000f }, { "densAmt", 0.0000f }, { "densSpeed", 1.0000f },
            { "vtOn", 1.0000f }, { "vtLoCutF", 2.0000f }, { "vtLoCut", 1.6000f }, { "vtLoBoostF", 4.0000f },
            { "vtLoBoost", 0.0000f }, { "vtMidF", 0.0000f }, { "vtMid", 2.0000f }, { "vtHiBoostF", 4.0000f },
            { "vtHiBoost", 1.1703f }, { "vtHfQ", 0.6000f }, { "vtHiCutF", 1.0000f }, { "vtHiCut", 0.0000f },
            { "vtIn", -0.2523f }, { "output", 0.8257f }, { "sfxOn", 0.0000f }, { "delayOn", 0.0000f },
            { "reverbOn", 0.0000f }, { "gateBypass", 1.0000f }, { "hpfSlope", 2.0000f } } },
        { "Clear Lead Vocal", {
            { "hpfFreq", 90.0f }, { "eqMidFreq", 400.0f }, { "eqMidGain", -2.0f }, { "eqMidQ", 1.2f },
            { "eqHiMidFreq", 3500.0f }, { "eqHiMidGain", 2.0f }, { "eqHighFreq", 10000.0f }, { "eqHighGain", 2.5f },
            { "deessAmount", 35.0f }, { "c76In", 40.0f }, { "c76Ratio", 1.0f }, { "c76Atk", 0.3f }, { "c76Rel", 200.0f },
            { "laPeak", 35.0f }, { "laGain", 15.0f }, { "pultHiFreq", 4.0f }, { "pultHiBoost", 3.0f },
            { "delayType", 0.0f }, { "delayTime", 250.0f }, { "delayFeedback", 0.25f }, { "delayMix", 0.08f },
            { "reverbType", 0.0f }, { "reverbSize", 0.45f }, { "reverbDecay", 0.5f }, { "reverbMix", 0.10f } } },
        { "Rap / Trap Vocal", {
            { "hpfFreq", 100.0f }, { "eqLowFreq", 120.0f }, { "eqLowGain", 2.0f }, { "eqMidFreq", 350.0f }, { "eqMidGain", -3.0f },
            { "eqHiMidFreq", 4000.0f }, { "eqHiMidGain", 3.0f }, { "eqHighFreq", 12000.0f }, { "eqHighGain", 3.0f },
            { "deessAmount", 45.0f }, { "c76In", 55.0f }, { "c76Ratio", 2.0f }, { "c76Atk", 0.15f }, { "c76Rel", 150.0f },
            { "laPeak", 40.0f }, { "laGain", 20.0f }, { "pultLowFreq", 3.0f }, { "pultLowBoost", 2.0f },
            { "pultHiFreq", 4.0f }, { "pultHiBoost", 4.0f },
            { "delayType", 3.0f }, { "delayTime", 280.0f }, { "delayFeedback", 0.3f }, { "delayMix", 0.12f },
            { "reverbType", 0.0f }, { "reverbSize", 0.4f }, { "reverbDecay", 0.4f }, { "reverbMix", 0.08f },
            { "sfxDouble", 1.0f }, { "sfxDoubleMix", 0.35f }, { "sfxP2", 0.7f }, { "sfxP3", 0.4f } } },
        { "Warm Intimate", {
            { "hpfFreq", 70.0f }, { "eqLowFreq", 150.0f }, { "eqLowGain", 2.0f }, { "eqHiMidFreq", 3000.0f }, { "eqHiMidGain", -1.5f },
            { "eqHighFreq", 8000.0f }, { "eqHighGain", 1.0f }, { "deessAmount", 25.0f },
            { "c76In", 25.0f }, { "c76Ratio", 0.0f }, { "c76Atk", 0.5f }, { "c76Rel", 400.0f },
            { "laPeak", 45.0f }, { "laGain", 12.0f }, { "pultLowFreq", 2.0f }, { "pultLowBoost", 3.0f }, { "pultLowAtten", 1.5f },
            { "pultHiFreq", 3.0f }, { "pultHiBoost", 2.0f },
            { "reverbType", 2.0f }, { "reverbSize", 0.3f }, { "reverbDecay", 0.5f }, { "reverbMix", 0.08f } } },
        { "Airy Pop", {
            { "hpfFreq", 100.0f }, { "eqHighFreq", 12000.0f }, { "eqHighGain", 4.0f }, { "eqHiMidFreq", 3000.0f }, { "eqHiMidGain", 1.5f },
            { "deessAmount", 45.0f }, { "c76In", 35.0f }, { "c76Ratio", 1.0f }, { "laPeak", 30.0f }, { "laGain", 15.0f },
            { "pultHiFreq", 6.0f }, { "pultHiBoost", 5.0f }, { "pultHiBw", 7.0f },
            { "delayType", 2.0f }, { "delayTime", 220.0f }, { "delayFeedback", 0.2f }, { "delayMix", 0.10f },
            { "reverbType", 1.0f }, { "reverbSize", 0.6f }, { "reverbDecay", 0.6f }, { "reverbMix", 0.15f },
            { "sfxChorus", 1.0f }, { "sfxChorusMix", 0.25f }, { "sfxP2", 0.5f }, { "sfxP3", 0.3f } } },
        { "Adlibs Estereo", {
            { "hpfFreq", 120.0f }, { "eqHighFreq", 10000.0f }, { "eqHighGain", 2.0f }, { "deessAmount", 40.0f },
            { "c76In", 45.0f }, { "c76Ratio", 1.0f }, { "laPeak", 35.0f }, { "laGain", 15.0f },
            { "sfxDry", 0.0f }, { "sfxDouble", 1.0f }, { "sfxDoubleMix", 0.8f }, { "sfxChorus", 1.0f }, { "sfxChorusMix", 0.3f },
            { "sfxWide", 1.0f }, { "sfxWideMix", 0.4f }, { "sfxP2", 1.0f }, { "sfxP3", 0.4f }, { "sfxTone", 0.7f },
            { "delayType", 3.0f }, { "delayTime", 300.0f }, { "delayFeedback", 0.3f }, { "delayMix", 0.18f },
            { "reverbType", 0.0f }, { "reverbSize", 0.5f }, { "reverbDecay", 0.5f }, { "reverbMix", 0.18f } } },
        { "Radio FX", {
            { "hpfFreq", 150.0f }, { "c76In", 55.0f }, { "c76Ratio", 2.0f }, { "laPeak", 40.0f }, { "laGain", 20.0f },
            { "sfxDry", 0.0f }, { "sfxRadio", 1.0f }, { "sfxRadioMix", 0.8f } } }
    };
    return presets;
}

juce::File OhRightVoxAudioProcessor::presetFolder() const
{
    auto dir = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
   #if JUCE_MAC
    dir = dir.getChildFile("Application Support");
   #endif
    return dir.getChildFile("OhRightVox").getChildFile("Presets");
}

juce::StringArray OhRightVoxAudioProcessor::getUserPresetNames() const
{
    juce::StringArray names;
    for (auto& f : presetFolder().findChildFiles(juce::File::findFiles, false, "*.orvpreset"))
        names.add(f.getFileNameWithoutExtension());
    names.sort(true);
    return names;
}

juce::String OhRightVoxAudioProcessor::getPresetName() const
{
    return parameters.state.getProperty("presetName").toString();
}

void OhRightVoxAudioProcessor::setPresetName(const juce::String& name)
{
    parameters.state.setProperty("presetName", name, nullptr);
}

bool OhRightVoxAudioProcessor::saveUserPreset(const juce::String& name)
{
    const auto clean = juce::File::createLegalFileName(name.trim());
    if (clean.isEmpty()) return false;
    auto dir = presetFolder();
    if (! dir.createDirectory().wasOk()) return false;
    setPresetName(clean);
    auto state = parameters.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    return xml != nullptr && xml->writeTo(dir.getChildFile(clean + ".orvpreset"));
}

bool OhRightVoxAudioProcessor::loadUserPreset(const juce::String& name)
{
    auto file = presetFolder().getChildFile(name + ".orvpreset");
    std::unique_ptr<juce::XmlElement> xml(juce::XmlDocument::parse(file));
    if (xml == nullptr || ! xml->hasTagName(parameters.state.getType())) return false;
    parameters.replaceState(juce::ValueTree::fromXml(*xml));
    setPresetName(name);
    return true;
}

bool OhRightVoxAudioProcessor::deleteUserPreset(const juce::String& name)
{
    return presetFolder().getChildFile(name + ".orvpreset").deleteFile();
}

void OhRightVoxAudioProcessor::loadFactoryPreset(int index)
{
    const auto& list = factoryPresets();
    if (index < 0 || index >= (int) list.size()) return;
    for (auto* prm : getParameters())
        prm->setValueNotifyingHost(prm->getDefaultValue());
    for (auto& kv : list[(size_t) index].values)
        if (auto* prm = parameters.getParameter(kv.first))
            prm->setValueNotifyingHost(prm->convertTo0to1(kv.second));
    setPresetName(list[(size_t) index].name);
}

juce::AudioProcessorEditor* OhRightVoxAudioProcessor::createEditor()
{
    return new OhRightVoxAudioProcessorEditor(*this);
}

void OhRightVoxAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = parameters.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void OhRightVoxAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (xml && xml->hasTagName(parameters.state.getType()))
        parameters.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new OhRightVoxAudioProcessor();
}
