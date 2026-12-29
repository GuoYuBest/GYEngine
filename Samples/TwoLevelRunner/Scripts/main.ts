interface Course {
    path: string;
    title: string;
    controls: string;
}

type RunState = "running" | "paused" | "failed" | "cleared";

interface MenuButton {
    id: string;
    label: string;
}

const autoRun: Course = {
    path: "Levels/AutoRun.gylevel",
    title: "1 / 2   Auto Run",
    controls: "Auto-run  |  Space jump  |  Esc pause  |  R restart"
};
const freeRun: Course = {
    path: "Levels/FreeRun.gylevel",
    title: "2 / 2   Free Run",
    controls: "WASD move  |  Space jump  |  Esc pause  |  R restart"
};
const timeLimitSeconds = 30;
const fallHeight = -4;
const saveSlot = "runner-progress";
const unlockedValue = "free-run-unlocked";

let course: Course | null = null;
let state: RunState = "running";
let remainingSeconds = timeLimitSeconds;
let shownSeconds = -1;
let freeRunUnlocked = false;

function showTime(): void {
    const wholeSeconds = Math.ceil(remainingSeconds);
    if (wholeSeconds === shownSeconds) {
        return;
    }
    shownSeconds = wholeSeconds;
    GYEngine.setHudText("timer", "Time  " + wholeSeconds + " s", "topLeft", 18, 84, 18);
    GYEngine.setHudProgress("time-bar", wholeSeconds / timeLimitSeconds, "topLeft", 18, 115, 166, 8);
}

function showRun(): void {
    GYEngine.clearHud();
    shownSeconds = -1;
    if (course === null) {
        return;
    }
    GYEngine.setHudText("course", course.title, "topLeft", 18, 15, 24);
    GYEngine.setHudText("controls", course.controls, "topLeft", 18, 53, 17);
    if (course === freeRun) {
        GYEngine.setHudText("route", "Follow the arrows to the right lane.", "topRight", -18, 15, 17);
    }
    showTime();
}

function showMenu(title: string, detail: string, buttons: MenuButton[]): void {
    GYEngine.clearHud();
    GYEngine.setHudText("status", title, "center", 0, -128, 36);
    GYEngine.setHudText("detail", detail, "center", 0, -81, 18);
    for (let index = 0; index < buttons.length; ++index) {
        const button = buttons[index];
        GYEngine.setHudButton(button.id, button.label, "center", 0, -31 + index * 40, 22);
    }
    GYEngine.setHudText("menu-controls", "Tab select  |  Enter confirm  |  R restart", "center", 0, 119, 16);
}

function showError(message: string): void {
    GYEngine.setHudText("notice", message, "center", 0, 153, 18);
}

function pauseRun(): void {
    state = "paused";
    GYEngine.setGamePaused(true);
    const buttons: MenuButton[] = [
        { id: "resume", label: "Resume" },
        { id: "retry", label: "Restart" }
    ];
    if (course === autoRun && freeRunUnlocked) {
        buttons.push({ id: "next", label: "Free Run" });
    } else if (course === freeRun) {
        buttons.push({ id: "first", label: "Auto Run" });
    }
    showMenu("Paused", course ? course.title : "", buttons);
}

function resumeRun(): void {
    state = "running";
    showRun();
    GYEngine.setGamePaused(false);
}

function failRun(reason: string): void {
    state = "failed";
    GYEngine.setGamePaused(true);
    showMenu("Try Again", reason, [{ id: "retry", label: "Restart" }]);
}

function clearRun(): void {
    state = "cleared";
    GYEngine.setGamePaused(true);
    GYEngine.playSound("Audio/Clear.wav");
    if (course === autoRun) {
        const saved = freeRunUnlocked || GYEngine.writeSave(saveSlot, unlockedValue);
        freeRunUnlocked = true;
        showMenu("Auto Run Clear", "Free Run unlocked.", [
            { id: "next", label: "Continue to Free Run" },
            { id: "retry", label: "Replay Auto Run" }
        ]);
        if (!saved) {
            showError("Progress could not be saved. You can still continue.");
        }
    } else {
        showMenu("Free Run Clear", "You reached the end of Free Run.", [
            { id: "first", label: "Return to Auto Run" },
            { id: "retry", label: "Replay Free Run" }
        ]);
    }
}

function openCourse(next: Course): void {
    if (!GYEngine.loadLevel(next.path)) {
        showError("Could not open the course.");
    }
}

GYEngine.registerGame({
    beginPlay() {
        const path = GYEngine.getCurrentLevel();
        if (path === autoRun.path) {
            course = autoRun;
        } else if (path === freeRun.path) {
            course = freeRun;
        }
        if (course === null) {
            GYEngine.setGamePaused(true);
            GYEngine.setHudText("status", "Open AutoRun or FreeRun to play.", "center", 0, 0, 24);
            return;
        }
        freeRunUnlocked = GYEngine.readSave(saveSlot) === unlockedValue;
        showRun();
    },
    onTriggerEnter(name: string) {
        if (course !== null && name === "Finish" && state === "running") {
            clearRun();
        }
    },
    tick(deltaSeconds: number) {
        if (course === null) {
            return;
        }
        if (GYEngine.getInputAction("Restart").pressed || GYEngine.wasHudButtonPressed("retry")) {
            if (!GYEngine.restartLevel()) {
                showError("Could not restart the course.");
            }
            return;
        }
        const pausePressed = GYEngine.getInputAction("Pause").pressed;
        if (state === "paused" && (pausePressed || GYEngine.wasHudButtonPressed("resume"))) {
            resumeRun();
            return;
        }
        if (state === "paused" || state === "cleared") {
            if (course === autoRun && freeRunUnlocked && GYEngine.wasHudButtonPressed("next")) {
                openCourse(freeRun);
            } else if (course === freeRun && GYEngine.wasHudButtonPressed("first")) {
                openCourse(autoRun);
            }
            return;
        }
        if (state !== "running") {
            return;
        }
        if (pausePressed) {
            pauseRun();
            return;
        }
        const position = GYEngine.getPlayerPosition();
        if (!position || position.y < fallHeight) {
            failRun("You fell off the course.");
            return;
        }
        remainingSeconds = Math.max(0, remainingSeconds - deltaSeconds);
        showTime();
        if (remainingSeconds === 0) {
            failRun("Time ran out.");
        }
    }
});
