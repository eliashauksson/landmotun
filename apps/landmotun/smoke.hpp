// `landmotun --smoke`: a scripted run of the app's main paths in the real window.
//
// It generates a small map, plays, pauses, steps, saves, loads, exports, and pushes keys, the
// wheel, clicks and drags into SDL's event queue, so that the app's own event loop, Dear ImGui's
// SDL backend and the handlers (view_input.cpp) run as they do for a person. Controls are clicked
// by the name they were drawn with (click_control; Places, places.hpp). Where a check is not about
// a control, it calls the function behind it (generate_action, save_world, ...). The desktop's
// file dialog is not opened: its callback is called as SDL would. A check passes or fails on the
// app's state, not on how anything looks.
//
// The script is a list of named checks (Smoke::entries), written in smoke*_checks.cpp; the engine
// and the events are in smoke.cpp. Each is called once per frame, after the frame is drawn. It
// queues events, which are pushed one per frame, as Dear ImGui trickles them in, and each event's
// `seen` function runs after the frame that handled it. A check ends passed, or failed with a
// reason, or fails by name after check_timeout_s.
//
// Expected views are worked out from what Dear ImGui saw (the pointer and its
// movement in each frame; the wheel is what was pushed, since Dear ImGui clears
// it when the frame ends), by the same view functions the handlers call. So a
// check is of the wiring: the maths belongs to test_view2d and test_view3d.
//
// A new control that a script can reach belongs here. Run it after changes to
// the app's input, panel or worker. It needs a window and a GPU, so `ctest` does
// not run it. The real pointer must stay out of the window, or still: its motion
// would be mixed in, and the run says so if it is.
#pragma once

#include <chrono>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <SDL3/SDL.h>
#include <imgui.h>

#include "controls.hpp"
#include "core/view2d.hpp"
#include "core/view3d.hpp"
#include "sim/world.hpp"
#include "view_input.hpp"

// What the app has just drawn.
struct SmokeFrame {
    SDL_Window* window;
    ControlsState& controls;
    ViewState& views;
    lm::MapRenderer& map;  // a check may pick what it shows
    FrameSize size;
};

// So little that the script's small maps come over some five frames, as large ones do.
inline constexpr std::size_t small_share = 100'000;
// More notches than any zoom range has: 1.1 to this power is above 10^8.
inline constexpr float wheel_to_limit = 200.0f;
inline constexpr float short_drag_px = 5.0f;  // just a drag (drag_starts_px)

bool same(const lm::View2D& a, const lm::View2D& b);
// Whether there is a file and it holds something, what it holds, and how many files with this
// extension a folder has.
bool is_file(const std::filesystem::path& path);
std::string file_bytes(const std::filesystem::path& path);
std::size_t count_files(const std::filesystem::path& folder, const char* extension);
// Where a target is on the map. Its height is left out: it follows the ground the target was
// last seated on, which has checks of its own.
bool same_ground_position(const lm::vec3& a, const lm::vec3& b);
bool stick_in_middle(const lm::Flight& plane);

class Smoke {
public:
    // Empties and creates folder, which must be out/smoke, and points the
    // worlds', exports' and screenshots' folders of controls into it, so that the
    // user's own are not used. Sets the pace to as fast as it can.
    Smoke(const std::filesystem::path& folder, ControlsState& controls);

    // Call it after every frame. Returns the app's exit status once the script
    // has passed (0) or a check has failed (1); nothing while it goes on.
    std::optional<int> after_frame(const SmokeFrame& frame);

private:
    struct Verdict {
        enum class Kind { waiting, passed, failed } kind = Kind::waiting;
        std::string text;  // what is waited for, what passed or why it failed
    };
    using Seen = std::function<std::optional<std::string>()>;
    // One event for one frame, and what to check once it has been handled.
    struct Step {
        SDL_Event event;
        Seen seen;
        // Not empty: a move to the middle of the control of this name (aim_at).
        std::string control = {};
    };
    struct Entry {
        const char* name;
        Verdict (Smoke::*run)();
    };
    static const std::vector<Entry>& entries();

    Verdict advance();
    static std::string num(double value);  // for messages
    static std::string cell_text(lm::CellIndex cell);
    static Verdict wait(std::string what) { return {Verdict::Kind::waiting, std::move(what)}; }
    static Verdict pass(std::string detail) { return {Verdict::Kind::passed, std::move(detail)}; }
    static Verdict fail(std::string why) { return {Verdict::Kind::failed, std::move(why)}; }
    // The check's next phase, and what it then waits for.
    Verdict go_on(int phase, std::string what) {
        phase_ = phase;
        return wait(std::move(what));
    }

    ControlsState& controls() const { return f_->controls; }
    ViewState& views() const { return f_->views; }
    // Every step that the worker has made is on screen.
    bool caught_up() const;
    // The run has stopped and its last picture is on screen.
    bool settled() const;
    std::int64_t shown_steps() const;
    // A point of the map clear of the groups at the left, in window units.
    ImVec2 map_point() const;
    // A point off the middle where 3D shows land when it shows the whole map.
    ImVec2 land_point() const;
    // The cell under the 3D camera's target, and the filled height of a cell.
    lm::CellIndex target_cell() const;
    double filled_at(lm::CellIndex cell) const;
    // The height under that target, of the finest ground there is.
    double ground_at_target() const;
    // Of the ground between this map's cells.
    int finest_level() const;

    // Event steps; each is queued and later pushed, one per frame.
    void queue(Step step) { script_.push_back(std::move(step)); }
    Step key_step(SDL_Keycode key, SDL_Scancode scancode, bool down, SDL_Keymod mod,
                  Seen seen = {});
    void press(SDL_Keycode key, SDL_Scancode scancode, Seen after_down = {},
               SDL_Keymod mod = SDL_KMOD_NONE);
    // Presses the key, with its modifiers, that types '+', '-' or '.' on this keyboard, or
    // the number pad's + or - if there is none. Notes in typed_with_ which it was.
    void type(char character, Seen after_down);
    // The key press of type alone.
    Step typed_step(char character, Seen after_down);
    // over_panel: whether the point is meant to be on a panel or on the map.
    Step move_to(ImVec2 point, bool over_panel = false);
    void click(ImVec2 point, bool over_panel, Seen after_up = {});
    // Queues a move to the middle of the control or group drawn under this name (Places),
    // looked up once it stands still. Fails with the name if it is not drawn.
    void aim_at(const char* control);
    // The same with a click.
    void click_control(const char* control, Seen after_up = {});
    // And with one more frame, for what shows one frame after the click.
    void click_then(const char* control, Seen seen);
    // Gives the next step, a move to a control, its place; until then, what it waits for.
    std::optional<Verdict> find_control();
    bool drawn(const char* name) const;  // in the last frame
    // Fails with otherwise unless holds() is true.
    static Seen expect(std::function<bool()> holds, std::string otherwise);
    // Shows a problem that is part of the check, and closes one that a check expected.
    void show_expected_error(std::string text = "Smoke failed: this problem is part of the check");
    void end_expected_error();
    // Counts the steps shown from now on.
    void count_from_now();
    // Waits until seconds have gone by since count_from_now, then passes with the number of
    // steps shown in them, or fails if it is not from least to most.
    Verdict count_steps(double seconds, std::int64_t least, std::int64_t most) const;
    Step text_step(const char* text, Seen seen);  // text must outlive the run
    // Clicks a number field, types text over what it holds, and Enter.
    void enter_number(const char* control, const char* text, Seen after_enter);
    // Waits a frame, then fails unless the New map page's foot warns, or not, that the world is
    // not saved.
    std::optional<Verdict> foot_warns(bool warns, const char* when);
    std::optional<std::string> change_world_under_page();
    // Whether the world, its steps or the settings are not those of saved_world_,
    // baseline_steps_ and kept_settings_.
    std::optional<std::string> world_or_settings_changed() const;
    // Whether the picture's record of the run has this line.
    bool run_has(const std::string& key, double value) const;
    // Keeps the settings, starts a run and clicks the button of a panel.
    void run_with_panel(const char* button);
    // Two more steps from baseline_steps_ on, or fails if the run has stopped.
    Verdict run_goes_on() const;
    // Stops the run, closes the panel and puts the settings back, then passes with detail.
    Verdict put_back_and_pass(std::string detail);
    ImVec2 window_size() const;
    static std::string size_text(ImVec2 size);
    static ImVec2 scaled(ImVec2 size);  // at this display's scale, in whole pixels
    // The sizes that the groups' places are checked at, and after them that of the start.
    ImVec2 check_size(std::size_t index) const;
    static std::size_t window_size_count();  // without that of the start
    // Shows a problem and begins with the first of them.
    void begin_sizes();
    // Makes the window this large; what it waits for until the groups stand still in it.
    std::optional<Verdict> settle_at(ImVec2 wanted);
    void pin_at(const lm::WorldPoint& spot);
    // Pins the card to the middle of the map and shows the numbers.
    void pin_middle();
    // Pins the card near the map's south edge, where the message lies over it in 2D.
    void pin_low();
    // What is wrong with these groups: one is missing, goes beyond the window or covers another.
    std::optional<std::string> crowded(std::span<const char* const> names) const;
    std::optional<std::string> crowded_beside(const char* panel) const;
    // Opens the page of worlds, then puts path in its path field and queues a click on that; true
    // once that is queued.
    bool click_path_field(const std::string& path);
    // Queues a click beside the page's fields.
    void leave_field();
    // Answers as the desktop's file dialog, from a thread of its own.
    void pick_file(const std::string& path);
    std::filesystem::path worlds_folder() const { return folder_ / "worlds"; }
    std::filesystem::path world_path(const std::string& name) const;  // in that folder
    // The bytes of the picture that the status names, or nothing if it names none.
    std::string last_screenshot() const;
    // Types a name into the page's field, in place of what is there. name must outlive the run.
    void type_name(const char* name);
    // What that comes to, without the page.
    void set_name(const char* name);
    // Takes a step, which leaves the world not saved, and whether it is on screen.
    void one_more_step();
    bool step_done() const;
    // Takes one more step if the check is at its start, and moves it on to phase 1; what it waits
    // for until that step is on screen.
    std::optional<Verdict> after_a_step();
    bool world_kept() const;
    std::optional<std::string> replaced_too_early();
    void ask_and_cancel(const std::string& tile);
    void save_behind(const std::string& tile);
    void use_page_buttons();
    std::optional<Verdict> card_gives_way();
    void pick_and_escape();
    // Queues the clicks that open the New map page: the world's button, and the page's first tile.
    void click_new_map(Seen after = {});
    // Fails, naming what was done, unless the path field holds expected.
    Seen path_is(std::string expected, const char* after);
    Step move_by(float dx, float dy, Seen seen = {});
    // Lets one more frame be drawn, for what shows one frame after its event.
    void queue_frame(Seen after = {}) { queue(move_by(1.0f, 0.0f, std::move(after))); }
    void queue_frames(int count);
    Step button_step(std::uint8_t button, bool down, Seen seen = {});
    Step wheel_step(float y, Seen seen);
    // Queues a drag of (dx, dy) on the map.
    void queue_drag(std::uint8_t button, float dx, float dy, Seen after = {});
    // Opens the list of the ground's colours and clicks the entry of this one.
    void choose_colour(lm::GroundColour colour, Seen after);
    // Fails unless the ground is natural and the button says so.
    Seen natural_shown(std::string otherwise);
    // The ground that 3D draws where the pointer is.
    std::optional<lm::vec3> spot_under_pointer() const;
    // Fails unless the pin is in the cell and drawn where the pointer is.
    Seen pinned_at_pointer(const char* where);
    // Whether the card shows what the pin's cell holds in the map on screen.
    bool card_is_true() const;
    // Fails unless the pin is still the one of kept_pin_.
    Seen pin_kept(std::string otherwise);
    // Queues what must leave the pin at this point: a drag and a click on a button.
    void queue_not_pinning(ImVec2 pinned);
    // Queues this many notches of the wheel and goes on to the next phase. Fails if there is no
    // ground under the mouse.
    Verdict turn_wheel(int count);
    // Slides the target along the line of sight to 9/10 of the way to the ground in the middle of
    // the screen, as a zoom can leave it, and gives that ground. Nothing without any, or if no
    // zoom came before.
    std::optional<lm::vec3> hang_target();
    // Whether the view shown is the fitted one.
    bool whole_map_shown(ViewMode mode) const;
    Seen pan_flat_by_seen_motion();
    Seen orbit_by_seen_motion();

    // Types text over what the help's search field holds, which has the keyboard; empty: clears it.
    // text must outlive the check. after runs a frame later.
    void search_help(const char* text, Seen after);

    // Shows all of the map in this view, without a pin.
    void show_all_of_map(ViewMode mode);
    std::optional<double> ground_under(const lm::vec3& at) const;
    // What is wrong with ground_shown, compared along the middle of the map with the levels it
    // should have.
    std::optional<std::string> wrong_ground() const;
    // What is wrong with a plane that has just been put in the air with this heading.
    std::optional<std::string> not_at_start(double heading_deg) const;
    // What is wrong just after the click on the land while a run plays, which must wait for the
    // step in progress. Asks for more steps to wait for.
    std::optional<std::string> not_waiting_there();
    // What is wrong with the view after a flight.
    std::optional<std::string> not_over_land_ahead() const;
    // Phases 0 and 1: shows all of the map in 3D and starts a flight there. Nothing once the
    // plane is in the air.
    std::optional<Verdict> after_take_off();
    // What is wrong unless the plane still flies as kept_flight_ does and the mouse did nothing.
    std::optional<std::string> flight_changed() const;
    // A check that goes through the steering keys from first to before end.
    Verdict steer_with(std::size_t first, std::size_t end, const char* done);
    // Queues a motion of the mouse, a click and a turn of the wheel, which must do nothing.
    void use_mouse_in_flight();
    // What is wrong in a kept bank with the picture's tilt, whose degrees off the wings it notes in
    // kept_value_.
    std::optional<std::string> picture_not_tilted();
    // Fails if the interface shows a focus that an arrow key has moved.
    std::optional<std::string> arrows_moved_focus() const;
    // What is wrong with the level plane in the last picture saved.
    std::optional<std::string> plane_not_in_picture() const;
    // Queues F12 in flight, which must show the plane, Esc, and F12 again, which must not.
    void take_flight_pictures();
    // Queues Esc, which must end the flight; then seen.
    void end_flight(Seen seen = {});
    // The same, and frames in which nothing of the flight may be left.
    void end_flight_for_good();
    struct KeyLine {
        std::string_view keys;  // of lm::KeyHelp
        std::function<void()> before;  // may be empty
        std::function<void()> press;
        std::function<bool()> changed;
    };
    std::vector<KeyLine> key_lines();

    // Colours the ground so and, a frame later, as before again; true from then.
    bool drawn_for_one_frame(lm::GroundColour ground);
    // Waits until the last frame was drawn at the finest level, then passes with the
    // count of frames. Fails after too many.
    Verdict wait_for_finest();

    // The checks. entries() has their order.
    Verdict check_generate();
    Verdict check_play();
    Verdict check_pause();
    Verdict check_step();
    Verdict check_picture_in_parts();
    Verdict check_save();
    Verdict check_load();
    Verdict check_picked_file();
    Verdict check_export();
    Verdict check_path_list();
    Verdict check_path_tab();
    Verdict check_uplift_overlay();
    Verdict check_sediment_overlay();
    Verdict check_hardness_overlay();
    Verdict check_help_search();
    Verdict check_help_topics();
    Verdict check_every_key();
    Verdict check_bar_play();
    Verdict check_space();
    Verdict check_one_step();
    Verdict check_pace_places();
    Verdict check_pace_holds();
    Verdict check_step_size_playing();
    Verdict check_step_size_typed();
    Verdict check_step_size_refused();
    Verdict check_message_goes();
    Verdict check_problem_stays();
    Verdict check_escape();
    Verdict check_list_in_front();
    Verdict check_hide();
    Verdict check_numbers_key();
    Verdict check_pin_2d();
    Verdict check_pin_3d();
    Verdict check_pin_behind_hill();
    Verdict check_card_copy();
    Verdict check_card_closes();
    Verdict check_card_during_run();
    Verdict check_groups_clear();
    Verdict check_groups_clear_with_panel();
    Verdict check_one_panel();
    Verdict check_process_beside_wrong_value();
    Verdict check_process_refused();
    Verdict check_process_reset();
    Verdict check_forcing_playing();
    Verdict check_forcing_stop();
    Verdict check_slider();
    Verdict check_help_while_hidden();
    Verdict check_edits_kept();
    Verdict check_change_with_pause();
    Verdict check_wheel_2d();
    Verdict check_closest_2d();
    Verdict check_drag_2d();
    Verdict check_home_2d();
    Verdict check_place_kept_from_2d();
    Verdict check_place_kept_from_3d();
    Verdict check_drag_3d();
    Verdict check_wheel_3d();
    Verdict check_drag_after_wheel();
    Verdict check_wheel_follows_mouse();
    Verdict check_turn_after_wheel();
    Verdict check_middle_after_wheel();
    Verdict check_pin_in_cut();
    Verdict check_card_over_notice();
    Verdict check_closest_3d();
    Verdict check_detail_arrives();
    Verdict check_low_eye();
    Verdict check_detail_switch();
    Verdict check_look_switch();
    Verdict check_detail_during_run();
    Verdict run_without_tiles(bool new_picture);
    Verdict check_detail_of_new_map();
    Verdict check_right_drag_3d();
    Verdict check_home_3d();
    Verdict check_ground_colours_3d();
    Verdict check_edge_drag_during_run();
    Verdict edge_approach(const lm::vec3& target);
    Verdict edge_push_on(const lm::vec3& target);
    Verdict check_target_level_at_switch();
    Verdict check_north_up();
    Verdict check_whole_map();
    Verdict check_corner_text();
    Verdict check_corner_button();
    Verdict check_colour_chosen();
    Verdict check_rivers();
    Verdict check_water();
    Verdict check_page_keeps_world();
    Verdict check_page_keys();
    Verdict check_preview_follows();
    Verdict check_page_edges();
    Verdict check_page_refused();
    Verdict check_page_buttons();
    Verdict check_page_cannot_create();
    Verdict check_page_create();
    Verdict check_page_not_saved();
    Verdict check_page_fits();
    Verdict check_world_without_layers();
    Verdict check_world_saved();
    Verdict check_world_never_over();
    Verdict check_world_save_key();
    Verdict check_world_asked();
    Verdict check_world_save_fails();
    Verdict check_world_load_fails();
    Verdict check_new_map_asks();
    Verdict check_card_and_numbers();
    Verdict check_worlds_page_fits();
    Verdict check_fly_given_up();
    Verdict check_fly_sky();
    Verdict check_fly_start();
    Verdict check_fly_jet();
    Verdict check_fly_after_failed_picture();
    Verdict check_fly_steering();
    Verdict check_fly_rudder_and_motor();
    Verdict check_fly_tilt();
    Verdict check_fly_screen();
    Verdict check_fly_crash();
    Verdict check_fly_edge();
    Verdict check_fly_small_window();
    Verdict check_fly_ended_by_others();
    // What is wrong with the bar of a world whose sea moves, or not, in this window.
    std::optional<std::string> bar_wrong(bool with_sea, bool two_rows) const;
    Verdict check_sea_in_bar();

    std::filesystem::path folder_;
    const SmokeFrame* f_ = nullptr;  // the frame being handled
    std::size_t check_ = 0;
    int phase_ = 0;  // where the current check is; 0 at its start
    std::chrono::steady_clock::time_point check_start_;
    bool started_ = false;
    std::deque<Step> script_;
    Seen awaiting_;  // the last pushed step's, to run after its frame
    ImVec2 pointer_{0.0f, 0.0f};

    // What checks carry from one frame to the next.
    bool expects_error_ = false;  // the check wants the app to report one
    std::string typed_with_;
    int aim_frames_ = 0;  // waited for a control to stand still
    int still_frames_ = 0;
    std::chrono::steady_clock::time_point counted_from_;
    std::optional<std::int64_t> first_steps_;  // of the first picture after a change
    double first_time_s_ = 0.0;
    double kept_value_ = 0.0;  // a setting to put back, or a figure for the end
    std::string counts_;       // for the check's line
    std::size_t window_size_ = 0;
    ImVec2 start_window_{0.0f, 0.0f};
    ImVec2 asked_window_{0.0f, 0.0f};
    std::size_t panel_case_ = 0;
    int cards_shown_ = 0;
    int asked_round_ = 0;  // of check_world_asked
    std::size_t flight_key_ = 0;  // of steer_with
    lm::Flight kept_flight_;
    std::size_t most_ahead_ = 0;  // tiles needed by the view ahead, of check_fly_tilt
    double air_s_ = 0.0;          // flown since it was set
    double kept_propeller_rad_ = 0.0;
    std::size_t counted_files_ = 0;
    lm::Config kept_settings_;  // to put back
    lm::Forcing kept_forcing_;
    bool between_shown_ = false;  // a value that the run had only for a while
    lm::MapPreview kept_preview_;
    float button_width_ = 0.0f;
    std::int64_t baseline_steps_ = 0;  // the steps shown where a check began to count
    int detail_frames_ = 0;  // waited for the finest level
    std::uint64_t detail_generation_ = 0;
    int detail_pictures_ = 0;
    int changes_on_the_way_ = 0;  // of what is drawn, while a picture's tiles came
    lm::GroundColour previous_ground_ = lm::GroundColour::natural;  // to put back
    bool previous_rivers_ = true;
    std::vector<std::string> screenshots_;  // the files' bytes
    double time_before_s_ = 0.0;
    int frames_arriving_ = 0;  // in which the picture was not yet complete
    int frames_in_parts_ = 0;
    int frames_map_arriving_ = 0;  // of new maps, since the check of Load set it back
    lm::World saved_world_;
    lm::View2D start_flat_;
    lm::View2D shadow_flat_;
    lm::OrbitCamera start_camera_;
    lm::OrbitCamera shadow_camera_;
    std::optional<Pin> kept_pin_;
    lm::CellCard kept_card_;
    lm::vec3 spot_;  // under the mouse when the wheel began to turn, or where a flight began
    lm::vec2 spot_pixel_;
    double over_ground_m_ = 0.0;
    std::string kept_text_;
    std::vector<std::string> help_searches_;
    std::size_t key_row_ = 0;  // of lm::key_help()
    int keys_pressed_ = 0;
    std::deque<std::string> kept_messages_;
    float kept_width_ = 0.0f;  // of the window
    ImVec2 kept_corner_{0.0f, 0.0f};  // of a button
    // The edge drag.
    float edge_sign_ = 1.0f;
    int edge_moves_ = 0;
    int edge_still_frames_ = 0;
    bool edge_moved_ = false;
    lm::vec3 edge_previous_;
    lm::vec3 edge_clamped_;
    double edge_level_ = 0.0;
    double edge_height_ = 0.0;
    lm::CellIndex edge_cell_;
    std::int64_t edge_last_steps_ = 0;
    int edge_pictures_ = 0;
};
