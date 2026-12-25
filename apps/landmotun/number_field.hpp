// A number that counts when it is entered: a field for it, whose refused text stays with the
// reason, and a slider before it. For the panels "Processes" and "Uplift and rain" and the New
// map page.
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>

#include "io/settings_help.hpp"
#include "places.hpp"
#include "session/number_settings.hpp"

// What a field and its slider remember from one frame to the next.
struct NumberField {
    std::string typed;
    std::string problem;        // why what is typed is refused; empty: it is not
    std::optional<float> held;  // the slider's place while it is dragged
    // As the field was drawn last.
    bool active = false;
    std::string shown;
};

struct NumberSlider {
    std::function<float(double)> place_of;  // of a value in shown units
    std::function<double(float)> value_at;
    float last = 100.0f;  // its places go from 0 to this
    // Only the whole places. A click on the grab then chooses its place too, since the value
    // can lie beside it.
    bool stops = false;
    float width = 0.0f;  // font sizes
};

// That of a setting, width in font sizes.
NumberSlider slider_of(const lm::SliderRange& range, float width);

// One number as the app shows it.
struct NumberRow {
    std::string place;  // the control's name (Places); the slider's is "<place>/slider"
    double shown = 0.0;
    bool changed = false;  // yellow
    std::optional<NumberSlider> slider = {};
    float number_at = 0.0f;  // pixels from the window's left edge; 0: right after the last item
    float number_width = 0.0f;  // font sizes
    std::function<void()> explain = {};  // of the last item drawn: the slider, then the field
};

// Draws the slider, if there is one, and the number in the same line. take gets a number that
// was entered, or the slider's when it is let go, and returns why it is refused: then the text
// stays in the field, with that as its problem. Returns what the number shows now, which
// follows a slider that is dragged. The unit and number_problem are the caller's.
double number_row(Places& places, NumberField& field, const NumberRow& row,
                  const std::function<std::optional<std::string>(double)>& take);

// The same for a whole number, without a slider. It is refused outside range.
void whole_row(Places& places, NumberField& field, const std::string& place,
               std::uint64_t shown, const lm::IntegerRange& range, float number_width,
               const std::function<void(std::uint64_t)>& take);

// The field's problem, if there is one, on lines of its own, recorded as "<place>/problem".
void number_problem(Places& places, const NumberField& field, const std::string& place);
