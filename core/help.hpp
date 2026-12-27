#pragma once
// What the panel says about a control when it is held. One entry for every button, toggle and list.
#include "ui.hpp"
namespace ui {
struct Help { char const *title = "", *text = ""; };
inline Help help(Id id, Page page, int arg = 0) {
    (void)arg;
    switch (id) {
    case None: return page == Page::Goal ? Help{"Suggestions", "Objects to move so the hardest inputs reach your <cy>Target</c>. Each one was tested by simulation. Look it over before you press <cb>Apply</c>."} : Help{};
    case TabResults: return {"Results", "Precision, chance per try and how many inputs fall in each frame window.\nNumbers belong to the run named at the top."};
    case TabMacros: case GoMacros: return {"Macros", "Record, play, edit and share runs. Macros of this level come first, the grey ones are from other levels."};
    case TabGoal: return {"Set Goal", "Place a flag and the mod finds a route to it, then measures it. It takes the portals on the way if it can.\nUse it while building, before you can play the part yourself. A found route is <cy>one</c> way through, not always the easiest."};
    case TabOptions: return {"Options", "What is drawn on screen. None of these change the measured windows, except <cy>Frame style</c>."};
    case Record: return {"Record", "Restarts the level and records your inputs at 240 steps a second, whatever your frame rate.\nWorks in normal and practice mode. Checkpoints are fine: deaths are cut out. The longest attempt is kept."};
    case Stop: return {"Stop", "Ends the recording and saves it, or stops the macro. After a macro you keep playing from where it stopped, without progress being saved."};
    case Import: return {"Import", "Opens <cg>.npm</c>, .gdr, .gdr2, .json, .cml or text macros.\nFiles from other bots only hold inputs, so Drift-proof playback has nothing to compare with. If one dies, Hairline offers to fix its timing."};
    case Analyse: case AnalyseRow: return {"Analyse", "Asks how precise, then finds how many frames each input can move without dying.\nIn a level the macro is played once first, so moving objects are exactly right. Long levels take longer; you can keep playing meanwhile."};
    case CancelPick: return {"Cancel", "Goes back without analysing anything. The numbers you have stay."};
    case PickMode: return arg == 3 ? Help{"Real game", "The game plays each input again and again, a frame earlier or later each time, until you die. No simulation decides, so wrong physics cannot cause <cr>x</c> or <cy>?</c>.\nTakes minutes. Pause to stop, finished inputs stay. Turn other bots off."} : Help{"How precise", "<cg>Precise</c> also re-times the next inputs to see if a shifted one can be saved. For final numbers.\n<cy>Quick</c> is several times faster and can show windows a little too small.\n<cl>Max</c> searches the furthest. In the background: play on or leave, a card top left says when it is done."};
    case AutoBeat: return {"Auto beat", "Finds a run through the level by itself, frame perfect if it has to be, and adds it to your <cg>macros</c>.\nIt can work in the <cy>background</c> while you use the menus. Hard levels can take hours. Not for platformer levels."};
    case BeatHide: return {"Do something else", "Goes to the main menu while Auto beat keeps working. A card top left shows how far it is.\nOpening a level or the editor stops it, but it can go on later."};
    case BeatStop: return {"Stop", "Ends the search and leaves the level. The best run so far is kept, so Auto beat can go on from there."};
    case BeatLeave: return {"Leave", "Goes back to the level's page. The run is in your macros if the level was beaten."};
    case BeatOpen: return {"Open", "Shows the level Auto beat is working on, or lets it go on after it got stuck."};
    case BeatPlay: return {"Play", "Opens the level and plays the run that was found. No progress is saved."};
    case BeatClose: return {"Close", "Removes the card. While Auto beat is still working it asks before stopping."};
    case Export: return {"Export", "Saves the result as JSON. It opens in the calculator at nandl.pages.dev with <cy>Import JSON</c>.\nIt also lists every step where the game and the simulation differ (<cy>?</c>). Send it along when you report wrong windows."};
    case Instant: return {"Instant checks", "Every press of the checkpoint button places one, with no cooldown.\nRecommended <cg>on</c> for practice recording. Many checkpoints in a huge level use more memory, because the game saves the whole level in each."};
    case AutoSend: return {"Auto analyse", "Analyses a recording as soon as it is saved.\nTurn it <cy>off</c> on a slow phone if you only want macros: recording then uses much less memory."};
    case PickRow: return page == Page::Edit ? Help{"Input", "Tap to select it for the buttons below. The number on the right is the frame at 240 a second, then the time."} : Help{"Macro", "Tap to select it for the buttons below. The right side shows inputs, length and how far it got."};
    case PagePrev: return {"Previous page", "Shows the five entries before these. The number beside it is the page you are on."};
    case PageNext: return {"Next page", "Shows the five entries after these. Macros of this level always come first."};
    case Play: return {"Play", "Restarts the level and plays the macro. Your touches are ignored until it ends. No progress is saved.\nIf the run leaves the recording you are told the percent and tick. Other bots or speedhacks can break it: switch them off."};
    case Edit: return {"Edit", "Opens the list of inputs to move, add or remove single frames, comment, or re-record a part."};
    case Rename: return {"Rename", "Gives the macro another name. If the name is taken, a number is added."};
    case Duplicate: return {"Copy", "Makes a copy. Do this before you edit something you want to keep."};
    case ExportRow: return {"Export macro", "<cg>GDR2</c> for other bots: inputs only.\n<cy>Full</c> (.npm) for this mod: also comments, saved positions and the random seed, so it plays back more reliably."};
    case Delete: return {"Delete", "Removes the macro file for good. You are asked first."};
    case Back: return {"Back", "Returns to the list. Asks first if there are unsaved changes."};
    case Save: return {"Save", "Writes the changes. Green means there is something to save.\nSaved positions after the first changed frame are dropped, because they no longer fit."};
    case Minus10: return {"-10 frames", "Moves the selected input 10 frames (42 ms) earlier. It stops before the previous input of the same button."};
    case Minus1: return {"-1 frame", "Moves the selected input 1 frame (4.2 ms) earlier."};
    case Plus1: return {"+1 frame", "Moves the selected input 1 frame (4.2 ms) later."};
    case Plus10: return {"+10 frames", "Moves the selected input 10 frames (42 ms) later. It stops before the next input of the same button."};
    case Flip: return {"Flip", "Turns a press into a release, or back. Two presses in a row count as one."};
    case Add: return {"Add", "Adds an input just after the selected one. A press is followed by a release, and the other way round."};
    case DelInput: return {"Delete input", "Removes the selected input. Usually its partner has to go too, or the button stays held."};
    case Note: return {"Comment", "Text shown top right when the run reaches this input. Leave it empty to remove it."};
    case SetEnd: return {"Set end", "Marks the selected input as the end of the part to re-record. Then select the start and press <cy>Re-record</c>. Press again to clear."};
    case Rerecord: return {"Re-record", "The macro plays up to the selected input, pauses, and you take over in practice mode.\nWith an end set, the macro carries on from there; that only works if you arrive close to where it was."};
    case Flag: return {"Flag", "Places or removes the flag. Drag it in the editor to where the route should end. Closer flags are found faster."};
    case GoalMinus: return {"Easier to reach target", "Lowers the window <cy>Suggest</c> aims for, down to 1 frame."};
    case GoalPlus: return {"Wider target", "Raises the window <cy>Suggest</c> aims for, up to 20 frames. 6 to 8 is comfortable for most players."};
    case Section: return {"Use selection", "Limits the analysis to the objects you selected. Select two or more first. With fewer, the whole level is used. Short sections are much faster."};
    case Suggest: return {"Suggest", "Looks for small moves of objects that widen inputs below the target. It only proposes; nothing in your level changes until you press <cb>Apply</c>."};
    case Apply: return {"Apply", "Moves this one object, after asking. The editor's undo button takes it back."};
    case ImportLevel: return {"Import level", "Adds a .gdlvl or .gmd level file to your created levels. It does not change the level that is open."};
    case OptMarkers: return {"Markers and path", "The line of the run with a ring and number at every input. A <cy>-</c> behind the number means release, no sign means click.\nTurn it off if a very busy level stutters."};
    case OptCounter: return {"Window counter", "Left side: inputs passed per window, share of the difficulty done, and precision so far.\nLevels with only 0 and 1 frame timings get half-frame rows, levels with nothing under 9 frames get rows from 9+ to 50+."};
    case OptComments: return {"Comments top right", "The hardest input, hard streaks, split or impossible windows, and how one changes with the input before.\n<cg>Ranges (2.3) to (1.9) across (10.8)</c>: from 2.3 to 1.9 as you move that input over its own 10.8 frames."};
    case OptFuture: return {"Show inputs ahead", "Also draws inputs you have not reached yet. Useful for learning a run. Off by default so nothing is spoiled."};
    case OptFree: return {"Show free releases", "Also marks releases that can happen at any time. They never count towards precision."};
    case OptDrift: return {"Drift-proof playback", "Compares playback with the recording every 4 steps and cancels tiny differences. Keep it <cg>on</c>.\nIt never saves a failed run: differences over 4 units are reported with percent and tick. No noclip is used."};
    case OptFrames: return {"Frame style", "<cg>Whole frames</c>: what vanilla allows, 240 a second.\n<cp>Sub-frame</c>: for Click Between Frames. More work for the phone.\n<cy>Auto</c> picks for you, and is recommended."};
    case SizeMinus: return {"Smaller markers", "Makes rings and numbers smaller, down to 50%. Good for crowded parts."};
    case RateMinus: case RatePlus: return {"Simulate FPS", "How the run looks to a game or screen that takes inputs <cg>once per frame</c> at this rate: counts windows <cp>shorter than one frame</c>, which can be missed however well you time them.\n<cy>Auto</c> uses your phone's rate. Precision stays the same."};
    case SizePlus: return {"Bigger markers", "Makes rings and numbers bigger, up to 250%. Good on small screens."};
    case More: return {"More settings", "Sounds, search range, accuracy limits, the NaNDL formula and replay speed. Each has its own description."};
    }
    return {};
}
inline constexpr Help kButtonHelp{"Hairline", "Opens the frame window tools: <cg>Quick</c>, <cy>Precise</c>, <cr>Max</c> and <cl>Set Goal</c> in the editor, or the panel with results and macros when paused.\nIn the panel, hold any button to read what it does."};
inline constexpr Help kMenuHelp[] = {
    {"Quick", "Fast numbers for the run you have. Windows can come out a little small, because following inputs are hardly re-timed. Use it while building."},
    {"Precise", "The numbers to trust. Following inputs are re-timed as well. Slower: on a long level expect to wait, or limit it with Use selection."},
    {"Max", "The most thorough search, in the background. Keep building, play, or leave the level. A card top left says when it is done and stays for 20 seconds."},
    {"Set Goal", "Place a flag and get a route to it with all its windows. No playtest needed."}};
}
