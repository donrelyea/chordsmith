#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <iostream>

int main (int argc, char** argv)
{
    if (argc < 2)
    {
        std::cerr << "usage: ChordsmithShot output.png [rock|synthwave|cinematic|edm|ambient|pop-punk]\n";
        return 1;
    }

    juce::ScopedJuceInitialiser_GUI gui;
    ChordsmithProcessor processor;
    if (argc >= 3)
    {
        const juce::String name (argv[2]);
        chordsmith::Genre genre = chordsmith::Genre::Rock;
        if (name.equalsIgnoreCase ("synthwave"))
            genre = chordsmith::Genre::Synthwave;
        else if (name.equalsIgnoreCase ("cinematic"))
            genre = chordsmith::Genre::Cinematic;
        else if (name.equalsIgnoreCase ("edm"))
            genre = chordsmith::Genre::Edm;
        else if (name.equalsIgnoreCase ("ambient"))
            genre = chordsmith::Genre::Ambient;
        else if (name.equalsIgnoreCase ("pop-punk") || name.equalsIgnoreCase ("poppunk"))
            genre = chordsmith::Genre::PopPunk;
        auto settings = chordsmith::presetSettings (genre);
        settings.seed = 1204;
        processor.replaceSettings (settings, false);
    }

    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
    editor->setSize (1280, 820);
    juce::Image image (juce::Image::ARGB, editor->getWidth(), editor->getHeight(), true);
    juce::Graphics graphics (image);
    editor->paintEntireComponent (graphics, true);

    juce::File out (argv[1]);
    out.deleteFile();
    juce::FileOutputStream stream (out);
    if (! stream.openedOk())
    {
        std::cerr << "could not write " << argv[1] << "\n";
        return 1;
    }
    juce::PNGImageFormat png;
    if (! png.writeImageToStream (image, stream))
    {
        std::cerr << "png encode failed\n";
        return 1;
    }
    std::cout << "wrote " << out.getFullPathName() << "\n";
    return 0;
}
