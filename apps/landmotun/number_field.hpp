// A number that counts when it is entered: a field for it, whose refused text stays with the
// reason, and what a slider beside it needs. For the panels "Processes" and "Uplift and rain".
#pragma once

#include <optional>
#include <string>

// What a field and its slider remember from one frame to the next.
struct NumberField {
    std::string typed;
    std::string problem;        // why what is typed is refused; empty: it is not
    std::optional<float> held;  // the slider's place while it is dragged
    // As the field was drawn last.
    bool active = false;
    std::string before;  // the text when it was not being typed in
    std::string shown;
};

// 10 digits at most: "0.05", "1.5e-5".
std::string number_text(double value);

// Draws the field, width in font sizes, with shown in it unless it is being typed in or holds
// what was refused; yellow if changed. Returns a number entered with Enter or by leaving the
// field; text that is no number becomes the problem. The caller sets problem for a number that
// it refuses.
std::optional<double> number_field(const char* id, NumberField& field, const std::string& shown,
                                   bool changed, float width);

// The field's problem, if there is one, on lines of its own.
void number_problem(const NumberField& field);

// Call it after a slider that began at place and returned moved: keeps the place in field.held
// while the slider is held, and returns it once, when it is let go somewhere else.
std::optional<float> slider_let_go(NumberField& field, float place, bool moved);
