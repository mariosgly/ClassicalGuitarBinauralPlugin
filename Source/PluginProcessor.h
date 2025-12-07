/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin processor.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>

//==============================================================================
/**
*/
class BinauralClassicalGuitarAudioProcessor  : public juce::AudioProcessor
{
public:
    //==============================================================================
    BinauralClassicalGuitarAudioProcessor();
    ~BinauralClassicalGuitarAudioProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

   #ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
   #endif

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    //==============================================================================
    const juce::String getName() const override;

    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    //==============================================================================
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    //==============================================================================
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;
    
    // Access to parameters from the editor
    juce::AudioProcessorValueTreeState& getAPVTS() { return apvts; }

    // Library folder API for the editor (path where BRIRs/ and Samples/ live)
    juce::File getLibraryFolder() const;
    void setLibraryFolder (const juce::File& folder);


private:
    //==============================================================================
    
    // Parameter state (ROOM choice + MIX dry/wet )
    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    
    // Sample-based instrument
    // Sample-based instrument: 3 velocity layers
    juce::Synthesiser synthLow;
    juce::Synthesiser synthMed;
    juce::Synthesiser synthHigh;
    bool samplerInitialised { false };

    // Helpers
    void initialiseSampler();
    void loadImpulseForRoom (int roomIndex);

    // NEW: helper to split incoming MIDI by velocity into 3 buffers
    void splitMidiByVelocity (const juce::MidiBuffer& source,
                              juce::MidiBuffer& lowBuffer,
                              juce::MidiBuffer& medBuffer,
                              juce::MidiBuffer& highBuffer);

    
    // Binaural convolution reverb
    juce::dsp::Convolution convolution;
    bool irLoaded { false };
    int  lastRoomChoice { -1 }; // index from ROOM parameter
    
    // Library folder path (root containing BRIRs/ and Samples/)
    juce::String libraryPath;   // stored as string, persisted in state
    
    
    
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BinauralClassicalGuitarAudioProcessor)
};


