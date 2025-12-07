/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin editor.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"

//==============================================================================
/**
*/
class BinauralClassicalGuitarAudioProcessorEditor  : public juce::AudioProcessorEditor
{
public:
    BinauralClassicalGuitarAudioProcessorEditor (BinauralClassicalGuitarAudioProcessor&);
    ~BinauralClassicalGuitarAudioProcessorEditor() override;

    //==============================================================================
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    // This reference is provided as a quick way for your editor to
    // access the processor object that created it.
    BinauralClassicalGuitarAudioProcessor& audioProcessor;
    
    // UI components
    juce::ComboBox roomBox;
    juce::Label    roomLabel;

    juce::Slider   mixSlider;
    juce::Label    mixLabel;

    juce::TextButton setFolderButton { "Set Library Folder..." };
    juce::Label      folderLabel;

    // Room image
    juce::Rectangle<int> roomImageArea;
    juce::Image          roomImage;
    
    // NEW: async FileChooser for library folder
    std::unique_ptr<juce::FileChooser> folderChooser;

    // Attachments to link UI <-> parameters
    using ComboAttachment  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;

    std::unique_ptr<ComboAttachment>  roomAttachment;
    std::unique_ptr<SliderAttachment> mixAttachment;

    void updateRoomVisual(); // reload image based on current room & library folder
    void chooseLibraryFolder();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BinauralClassicalGuitarAudioProcessorEditor)
};



