/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin editor.

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
BinauralClassicalGuitarAudioProcessorEditor::BinauralClassicalGuitarAudioProcessorEditor
    (BinauralClassicalGuitarAudioProcessor& p)
    : AudioProcessorEditor (&p),
      audioProcessor (p)
{
    auto& apvts = audioProcessor.getAPVTS();

    // --- ROOM selector ---
    roomLabel.setText ("Room", juce::dontSendNotification);
    roomLabel.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (roomLabel);

    roomBox.addItem ("Paulson 620",     1);
    roomBox.addItem ("Frederick Loewe", 2);
    roomBox.addItem ("Dolan", 3);
    roomBox.addItem ("Dry", 4);
    addAndMakeVisible (roomBox);

    roomAttachment = std::make_unique<ComboAttachment> (apvts, "ROOM", roomBox);

    roomBox.onChange = [this] { updateRoomVisual(); };

    // --- Dry/Wet slider on the right ---
    mixLabel.setText ("Dry/Wet", juce::dontSendNotification);
    mixLabel.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (mixLabel);

    mixSlider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    mixSlider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 20);
    addAndMakeVisible (mixSlider);

    mixAttachment = std::make_unique<SliderAttachment> (apvts, "MIX", mixSlider);

    // --- Library folder selection ---
    addAndMakeVisible (setFolderButton);
    setFolderButton.onClick = [this] { chooseLibraryFolder(); };

    folderLabel.setText ("(no folder selected)", juce::dontSendNotification);
    folderLabel.setJustificationType (juce::Justification::centredLeft);
    folderLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    addAndMakeVisible (folderLabel);

    // Initialise folder label from processor state
    auto currentFolder = audioProcessor.getLibraryFolder();
    if (currentFolder.isDirectory())
        folderLabel.setText (currentFolder.getFullPathName(), juce::dontSendNotification);

    setSize (550, 340);

    // Initial image for current room
    updateRoomVisual();
}

BinauralClassicalGuitarAudioProcessorEditor::~BinauralClassicalGuitarAudioProcessorEditor()
{
}

//==============================================================================
//==============================================================================
void BinauralClassicalGuitarAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black);

    // Title
    g.setColour (juce::Colours::white);
    g.setFont (18.0f);
    g.drawFittedText ("Binaural Classical Guitar Reverb",
                      getLocalBounds().removeFromTop (30),
                      juce::Justification::centred, 1);

    // Draw room image
    if (! roomImageArea.isEmpty())
    {
        if (roomImage.isValid())
        {
            // scale to fit area, maintaining aspect ratio
            g.drawImage (roomImage,
                         roomImageArea.toFloat(),
                         juce::RectanglePlacement::stretchToFit);
        }
        else
        {
            // Fallback: coloured rectangle with text
            int id = roomBox.getSelectedId();
            juce::Colour roomColour = juce::Colours::darkgrey;
            juce::String roomName   = "Unknown";

            switch (id)
            {
                case 1: roomColour = juce::Colours::darkgreen; roomName = "Paulson 620";     break;
                case 2: roomColour = juce::Colours::darkred;   roomName = "Frederick Loewe"; break;
                case 3: roomColour = juce::Colours::darkviolet;  roomName = "Dolan"; break;
                case 4: roomColour = juce::Colours::dimgrey;   roomName = "Dry"; break;
                default: break;
            }

            g.setColour (roomColour);
            g.fillRect (roomImageArea);

            g.setColour (juce::Colours::white.withAlpha (0.9f));
            g.drawRect (roomImageArea, 2);

            g.setFont (16.0f);
            g.drawFittedText (roomName,
                              roomImageArea.reduced (10),
                              juce::Justification::centred, 1);
        }
    }
}

void BinauralClassicalGuitarAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (10);

    // Top title space
    area.removeFromTop (30);

    // Top strip: folder button + label
    auto topStrip = area.removeFromTop (30);
    setFolderButton.setBounds (topStrip.removeFromLeft (180).reduced (0, 2));
    folderLabel.setBounds (topStrip);

    // Right side: Dry/Wet control
    auto right = area.removeFromRight (150);
    auto rightTop = right.removeFromTop (20);
    mixLabel.setBounds (rightTop);
    mixSlider.setBounds (right.reduced (10));

    // Bottom: room label + dropdown
    auto bottom = area.removeFromBottom (40);
    auto labelWidth = 60;
    roomLabel.setBounds (bottom.removeFromLeft (labelWidth));
    roomBox.setBounds   (bottom.reduced (5));

    // Remaining center: "image"
    roomImageArea = area.reduced (10);
}

void BinauralClassicalGuitarAudioProcessorEditor::updateRoomVisual()
{
    // Load image based on current ROOM parameter and library folder
    roomImage = juce::Image(); // reset

    auto baseFolder = audioProcessor.getLibraryFolder();
    auto brirFolder = baseFolder.getChildFile ("BRIRs");

    int id = roomBox.getSelectedId(); // 1-based from ComboBox
    juce::File imgFile;

    switch (id)
    {
        case 1: imgFile = brirFolder.getChildFile ("Paulson.png"); break;
        case 2: imgFile = brirFolder.getChildFile ("Theater.png"); break;
        case 3: imgFile = brirFolder.getChildFile ("Dolan.png"); break;
        case 4: // Dry -> maybe show nothing or some neutral image
        default:
            break;
    }

    if (imgFile.existsAsFile())
    {
        juce::FileInputStream inStream (imgFile);
        if (inStream.openedOk())
        {
            roomImage = juce::ImageFileFormat::loadFrom (inStream);
        }
    }

    repaint();
}

void BinauralClassicalGuitarAudioProcessorEditor::chooseLibraryFolder()
{
    auto startDir = audioProcessor.getLibraryFolder();

    // create chooser and keep it alive on the editor
    folderChooser = std::make_unique<juce::FileChooser>(
        "Select root folder containing BRIRs/ and Samples/",
        startDir,
        juce::String(),  // no wildcard needed, we’re picking a directory
        true);

    auto flags = juce::FileBrowserComponent::openMode
               | juce::FileBrowserComponent::canSelectDirectories;

    folderChooser->launchAsync (flags,
        [this](const juce::FileChooser& fc)
        {
            auto folder = fc.getResult();

            if (folder.isDirectory())
            {
                audioProcessor.setLibraryFolder (folder);
                folderLabel.setText (folder.getFullPathName(),
                                     juce::dontSendNotification);

                // reload image for the new folder
                updateRoomVisual();
            }

            // release chooser when done
            folderChooser.reset();
        });
}



