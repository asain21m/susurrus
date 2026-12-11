#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace vfx::ui
{

// Search box with list-style keys: Down / Up hand the focus to the result list (onDownKey / onUpKey),
// Escape clears the text (onEscapeKey still runs, after the text is cleared), Return runs onReturnKey.
class SearchField : public juce::TextEditor
{
public:
    SearchField() { setSelectAllWhenFocused (false); }

    std::function<void()> onDownKey, onUpKey;

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::downKey && onDownKey) { onDownKey(); return true; }
        if (key == juce::KeyPress::upKey && onUpKey)     { onUpKey(); return true; }
        if (key == juce::KeyPress::escapeKey)
        {
            const bool hadText = getText().isNotEmpty();
            if (hadText)
            {
                setText ({}, true); // fires onTextChange
            }
            if (onEscapeKey) onEscapeKey();
            return true;
        }
        return juce::TextEditor::keyPressed (key);
    }
};

} // namespace vfx::ui
