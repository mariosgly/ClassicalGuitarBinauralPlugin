/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin processor.

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
BinauralClassicalGuitarAudioProcessor::BinauralClassicalGuitarAudioProcessor()
#ifndef JucePlugin_PreferredChannelConfigurations
     : AudioProcessor (BusesProperties()
                     #if ! JucePlugin_IsMidiEffect
                      #if ! JucePlugin_IsSynth
                       .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                      #endif
                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                     #endif
                       ),
    apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
#endif
{
}

BinauralClassicalGuitarAudioProcessor::~BinauralClassicalGuitarAudioProcessor()
{
}

//==============================================================================
// Parameter layout: ROOM (choice) + MIX (0..1)
juce::AudioProcessorValueTreeState::ParameterLayout
BinauralClassicalGuitarAudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    // Version 1 of our parameters
    layout.add (std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { "ROOM", 1 },
        "Room",
        juce::StringArray { "Paulson", "Theater", "Dolan", "Dry" },
        0));

    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "MIX", 1 },
        "Dry/Wet",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f),
        0.3f)); // default: 30% wet

    return layout;
}


//==============================================================================
const juce::String BinauralClassicalGuitarAudioProcessor::getName() const
{
    return JucePlugin_Name;
}

bool BinauralClassicalGuitarAudioProcessor::acceptsMidi() const
{
   #if JucePlugin_WantsMidiInput
    return true;
   #else
    return false;
   #endif
}

bool BinauralClassicalGuitarAudioProcessor::producesMidi() const
{
   #if JucePlugin_ProducesMidiOutput
    return true;
   #else
    return false;
   #endif
}

bool BinauralClassicalGuitarAudioProcessor::isMidiEffect() const
{
   #if JucePlugin_IsMidiEffect
    return true;
   #else
    return false;
   #endif
}

double BinauralClassicalGuitarAudioProcessor::getTailLengthSeconds() const
{
    return 2.0;
}

int BinauralClassicalGuitarAudioProcessor::getNumPrograms()
{
    return 1;
}

int BinauralClassicalGuitarAudioProcessor::getCurrentProgram()
{
    return 0;
}

void BinauralClassicalGuitarAudioProcessor::setCurrentProgram (int index)
{
}

const juce::String BinauralClassicalGuitarAudioProcessor::getProgramName (int index)
{
    return {};
}

void BinauralClassicalGuitarAudioProcessor::changeProgramName (int index, const juce::String& newName)
{
}

//==============================================================================
void BinauralClassicalGuitarAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    synthLow.setCurrentPlaybackSampleRate (sampleRate);
    synthMed.setCurrentPlaybackSampleRate (sampleRate);
    synthHigh.setCurrentPlaybackSampleRate (sampleRate);

    if (! samplerInitialised)
    {
        initialiseSampler();
        samplerInitialised = true;
    }

    // Convolution
    juce::dsp::ProcessSpec spec;
    spec.sampleRate       = sampleRate;
    spec.maximumBlockSize = static_cast<juce::uint32> (samplesPerBlock);
    spec.numChannels      = 2;

    convolution.prepare (spec);
    convolution.reset();

    // Load initial IR for default room
    auto* roomParam = apvts.getRawParameterValue ("ROOM");
    lastRoomChoice  = static_cast<int> (roomParam->load());
    loadImpulseForRoom (lastRoomChoice);
}


void BinauralClassicalGuitarAudioProcessor::releaseResources()
{
    convolution.reset();
}

#ifndef JucePlugin_PreferredChannelConfigurations
bool BinauralClassicalGuitarAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
  #if JucePlugin_IsMidiEffect
    juce::ignoreUnused (layouts);
    return true;
  #else
    auto mainOut = layouts.getMainOutputChannelSet();

    if (mainOut != juce::AudioChannelSet::mono()
     && mainOut != juce::AudioChannelSet::stereo())
        return false;

   #if ! JucePlugin_IsSynth
    if (mainOut != layouts.getMainInputChannelSet())
        return false;
   #endif

    return true;
  #endif
}
#endif

void BinauralClassicalGuitarAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples  = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();

    // Clear any extra output channels
    auto totalNumInputChannels  = getTotalNumInputChannels();
    auto totalNumOutputChannels = getTotalNumOutputChannels();
    for (auto i = totalNumInputChannels; i < totalNumOutputChannels; ++i)
        buffer.clear (i, 0, numSamples);

    // Check if ROOM parameter changed, reload IR if needed
    auto* roomParam = apvts.getRawParameterValue ("ROOM");
    int roomIndex   = static_cast<int> (roomParam->load());
    if (roomIndex != lastRoomChoice)
    {
        loadImpulseForRoom (roomIndex);
        lastRoomChoice = roomIndex;
    }

    // --- Split MIDI by velocity into 3 layers ---
    juce::MidiBuffer midiLow, midiMed, midiHigh;
    splitMidiByVelocity (midiMessages, midiLow, midiMed, midiHigh);

    // --- Render instrument into buffer ---
    buffer.clear();
    synthLow .renderNextBlock (buffer, midiLow,  0, numSamples);
    synthMed .renderNextBlock (buffer, midiMed,  0, numSamples);
    synthHigh.renderNextBlock (buffer, midiHigh, 0, numSamples);


    // Copy dry signal
    juce::AudioBuffer<float> dryBuffer;
    dryBuffer.makeCopyOf (buffer);

    // Create wet path
    juce::AudioBuffer<float> wetBuffer;
    wetBuffer.makeCopyOf (buffer);

    if (irLoaded)
    {
        juce::dsp::AudioBlock<float> wetBlock (wetBuffer);
        juce::dsp::ProcessContextReplacing<float> context (wetBlock);
        convolution.process (context);
    }
    else
    {
        wetBuffer.clear();
    }

    // Dry/Wet mix
    auto* mixParam = apvts.getRawParameterValue ("MIX");
    const float mix = mixParam->load();      // 0..1
    const float dry = 1.0f - mix;

    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto* dryData = dryBuffer.getReadPointer (ch);
        auto* wetData = wetBuffer.getReadPointer (ch);
        auto* outData = buffer.getWritePointer (ch);

        for (int n = 0; n < numSamples; ++n)
            outData[n] = dry * dryData[n] + mix * wetData[n];
    }
}

void BinauralClassicalGuitarAudioProcessor::splitMidiByVelocity (const juce::MidiBuffer& source,
                                                                 juce::MidiBuffer& lowBuffer,
                                                                 juce::MidiBuffer& medBuffer,
                                                                 juce::MidiBuffer& highBuffer)
{
    for (const auto metadata : source)
    {
        const auto msg   = metadata.getMessage();
        const auto pos   = metadata.samplePosition;

        if (msg.isNoteOn())
        {
            const int vel = msg.getVelocity();

            if (vel <= 42)
                lowBuffer.addEvent (msg, pos);
            else if (vel <= 85)
                medBuffer.addEvent (msg, pos);
            else
                highBuffer.addEvent (msg, pos);
        }
        else if (msg.isNoteOff()
              || msg.isAllNotesOff()
              || msg.isAllSoundOff())
        {
            lowBuffer .addEvent (msg, pos);
            medBuffer .addEvent (msg, pos);
            highBuffer.addEvent (msg, pos);
        }
        else
        {
            lowBuffer .addEvent (msg, pos);
            medBuffer .addEvent (msg, pos);
            highBuffer.addEvent (msg, pos);
        }
    }
}


//==============================================================================
// Sampler initialisation – load guitar samples into JUCE Synthesiser
void BinauralClassicalGuitarAudioProcessor::initialiseSampler()
{
    // Clear everything
    synthLow .clearVoices();  synthLow .clearSounds();
    synthMed .clearVoices();  synthMed .clearSounds();
    synthHigh.clearVoices();  synthHigh.clearSounds();

    // Add voices (polyphony) – same number for each layer
    const int numVoices = 8;
    for (int i = 0; i < numVoices; ++i)
    {
        synthLow .addVoice (new juce::SamplerVoice());
        synthMed .addVoice (new juce::SamplerVoice());
        synthHigh.addVoice (new juce::SamplerVoice());
    }

    juce::AudioFormatManager formatManager;
    formatManager.registerBasicFormats();

    auto baseFolder    = getLibraryFolder();

    auto sustainFolder = baseFolder
                            .getChildFile ("Samples")
                            .getChildFile ("sustain");

    auto metaFile = sustainFolder.getChildFile ("samples.json");

    if (! metaFile.existsAsFile())
    {
        DBG ("samples.json not found: " << metaFile.getFullPathName());
        return;
    }

    juce::String jsonText = metaFile.loadFileAsString();
    juce::var json = juce::JSON::parse (jsonText);

    if (! json.isArray())
    {
        DBG ("samples.json: root is not an array");
        return;
    }

    auto addSampleToSynth = [&] (juce::Synthesiser& targetSynth,
                                 const juce::File& wavFile,
                                 int midiNote)
    {
        std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (wavFile));
        if (reader == nullptr)
        {
            DBG ("Could not create reader for " << wavFile.getFullPathName());
            return;
        }

        juce::BigInteger noteRange;
        noteRange.setBit (midiNote);

        const double attackSecs  = 0.005;
        const double releaseSecs = 0.25;
        const double maxLenSecs  = reader->lengthInSamples / reader->sampleRate + 2.0;

        auto* sound = new juce::SamplerSound (wavFile.getFileNameWithoutExtension(),
                                              *reader,
                                              noteRange,
                                              midiNote,
                                              attackSecs,
                                              releaseSecs,
                                              maxLenSecs);

        // No setLoopPoints() here – older JUCE
        targetSynth.addSound (sound);
    };

    // Iterate over all entries in samples.json
    for (const juce::var& item : *json.getArray())
    {
        const auto* obj = item.getDynamicObject();
        if (obj == nullptr)
            continue;

        juce::String articulation = obj->getProperty ("articulation").toString();
        if (articulation != "sustain")
            continue;

        juce::String layer = obj->getProperty ("layer").toString(); // "low","med","high"
        juce::String fileName = obj->getProperty ("file").toString();
        int midiNote = (int) obj->getProperty ("midi");

        juce::File wavFile = sustainFolder
                                .getChildFile (layer)
                                .getChildFile (fileName);

        if (! wavFile.existsAsFile())
        {
            DBG ("Missing WAV: " << wavFile.getFullPathName());
            continue;
        }

        if (layer == "low")
            addSampleToSynth (synthLow,  wavFile, midiNote);
        else if (layer == "med")
            addSampleToSynth (synthMed,  wavFile, midiNote);
        else if (layer == "high")
            addSampleToSynth (synthHigh, wavFile, midiNote);
    }

    DBG ("Sampler initialised from samples.json");
}


//==============================================================================
// BRIR loading – pick file based on ROOM parameter
void BinauralClassicalGuitarAudioProcessor::loadImpulseForRoom (int roomIndex)
{
    auto baseFolder = getLibraryFolder();
    auto brirFolder = baseFolder.getChildFile ("BRIRs");

    juce::File irFile;

    // roomIndex matches AudioParameterChoice index: 0=Paulson,1=F.Loewe,2=Dolan, 3=Dry
    switch (roomIndex)
    {
        case 0: irFile = brirFolder.getChildFile ("Paulson_BRIR.wav"); break;
        case 1: irFile = brirFolder.getChildFile ("Theater_BRIR.wav"); break;
        case 2: irFile = brirFolder.getChildFile ("Dolan_BRIR.wav"); break;
        case 3:
        default:
            convolution.reset();
            irLoaded = false;
            DBG ("No BRIR (Dry) or invalid room.");
            return;
    }

    if (! irFile.existsAsFile())
    {
        DBG ("BRIR file missing: " << irFile.getFullPathName());
        convolution.reset();
        irLoaded = false;
        return;
    }

    try
    {
        convolution.reset();
        convolution.loadImpulseResponse (irFile,
                                         juce::dsp::Convolution::Stereo::yes,
                                         juce::dsp::Convolution::Trim::yes,
                                         0); // use entire file
        irLoaded = true;
        DBG ("Loaded BRIR: " << irFile.getFullPathName());
    }
    catch (...)
    {
        DBG ("Error loading BRIR");
        irLoaded = false;
    }
}


//==============================================================================
// Library folder API
juce::File BinauralClassicalGuitarAudioProcessor::getLibraryFolder() const
{
    // If the user has selected and we have stored a path, return it
    if (libraryPath.isNotEmpty())
        return juce::File (libraryPath);

    // No library set yet
    return juce::File();
}


void BinauralClassicalGuitarAudioProcessor::setLibraryFolder (const juce::File& folder)
{
    if (! folder.isDirectory())
        return;

    libraryPath = folder.getFullPathName();

    // If the plugin is already running, reinitialise sampler + BRIR immediately
    if (getSampleRate() > 0.0)
    {
        samplerInitialised = false;
        initialiseSampler();
        samplerInitialised = true;

        auto* roomParam = apvts.getRawParameterValue ("ROOM");
        lastRoomChoice  = static_cast<int> (roomParam->load());
        loadImpulseForRoom (lastRoomChoice);
    }
}


//==============================================================================
bool BinauralClassicalGuitarAudioProcessor::hasEditor() const
{
    return true; // (change this to false if you choose to not supply an editor)
}

juce::AudioProcessorEditor* BinauralClassicalGuitarAudioProcessor::createEditor()
{
    return new BinauralClassicalGuitarAudioProcessorEditor (*this);
}

//==============================================================================
void BinauralClassicalGuitarAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());

    // Store library path as an attribute
    xml->setAttribute ("libraryPath", libraryPath);

    copyXmlToBinary (*xml, destData);
}

void BinauralClassicalGuitarAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));

    if (xmlState != nullptr && xmlState->hasTagName (apvts.state.getType()))
    {
        // Restore APVTS state
        apvts.replaceState (juce::ValueTree::fromXml (*xmlState));

        // Restore library path (if present)
        libraryPath = xmlState->getStringAttribute ("libraryPath", "");
    }
}

//==============================================================================
// This creates new instances of the plugin..
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new BinauralClassicalGuitarAudioProcessor();
}


