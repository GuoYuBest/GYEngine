interface GYGameScript {
    beginPlay?(): void;
    tick?(deltaSeconds: number): void;
    /** Called before tick when the local Pawn enters a trigger volume. */
    onTriggerEnter?(name: string): void;
    /** Called before tick when the local Pawn leaves a trigger volume. */
    onTriggerExit?(name: string): void;
}

interface GYPlayerMoveInput {
    forward: number;
    right: number;
}

interface GYPosition {
    x: number;
    y: number;
    z: number;
}

/** A decimal string scoped to the current level. */
type GYActorId = string;

interface GYActorTransform {
    position: GYPosition;
    /** x is pitch, y is yaw, z is roll, all in degrees. */
    rotation: GYPosition;
    scale: GYPosition;
    visible: boolean;
}

interface GYInputActionState {
    down: boolean;
    pressed: boolean;
    released: boolean;
}

type GYHudAnchor = "topLeft" | "topRight" | "bottomLeft" | "bottomRight" | "center";

declare const GYEngine: {
    registerGame(game: GYGameScript): void;
    setActorRotation(name: string, pitch: number, yaw: number, roll: number): boolean;
    findActorId(name: string): GYActorId | null;
    getActorTransform(id: GYActorId): GYActorTransform | null;
    setActorPosition(id: GYActorId, x: number, y: number, z: number): boolean;
    setActorRotationById(id: GYActorId, pitch: number, yaw: number, roll: number): boolean;
    setActorScale(id: GYActorId, x: number, y: number, z: number): boolean;
    /** Change mesh visibility. Collision and other gameplay behavior remain active. */
    setActorVisible(id: GYActorId, visible: boolean): boolean;
    /** Spawn an empty Actor owned by this gameplay instance. */
    spawnActor(name: string): GYActorId | null;
    /** Destroy an Actor returned by spawnActor. */
    destroyActor(id: GYActorId): boolean;
    /** Transfer player control to the uniquely named Pawn in the current level. */
    possessPawn(name: string): boolean;
    unpossessPawn(): void;
    getControlledPawnName(): string | null;
    /** Move the controlled Pawn using local axes in [-1, 1] and a delta in seconds. */
    movePlayer(forward: number, right: number, deltaSeconds: number): boolean;
    /** Set the controlled Pawn's absolute orientation in degrees. */
    setPlayerRotation(pitch: number, yaw: number, roll: number): boolean;
    /** Read the latest forward and right movement axes, including when default movement is disabled. */
    getPlayerMoveInput(): GYPlayerMoveInput;
    /** Disable built-in WASD movement before driving the Pawn from a script. */
    setDefaultPlayerMovementEnabled(enabled: boolean): void;
    /** Select a uniquely named Camera in the current level as the player's view. */
    setPlayerCamera(name: string): boolean;
    setPlayerCameraById(id: GYActorId): boolean;
    getGameplayCameraPosition(): GYPosition | null;
    /** Read the controlled Pawn's world position, or null when no Pawn is controlled. */
    getPlayerPosition(): GYPosition | null;
    isRunnerGrounded(): boolean;
    /** Request a grounded jump on the next gameplay update. */
    jumpRunner(): boolean;
    /** Restore the runner's starting transform and clear transient running state. */
    resetRunner(): boolean;
    /** Pause or resume the controlled runner. */
    setRunnerPaused(paused: boolean): boolean;
    /** True during the gameplay update in which the Pawn entered the named trigger. */
    hasEnteredTrigger(name: string): boolean;
    /** True during the gameplay update in which the Pawn left the named trigger. */
    hasExitedTrigger(name: string): boolean;
    /** True while the controlled Pawn overlaps the named trigger. */
    isOverlappingTrigger(name: string): boolean;
    /** Read a named project's keyboard action. Missing actions return a neutral state. */
    getInputAction(name: string): GYInputActionState;
    /** Create or replace text aligned to an anchor. Layout values are in screen pixels. */
    setHudText(id: string, text: string, anchor: GYHudAnchor, x: number, y: number, fontPixels: number): boolean;
    /** Create or replace a progress bar. The fill fraction is between 0 and 1. */
    setHudProgress(id: string, value: number, anchor: GYHudAnchor, x: number, y: number, width: number, height: number): boolean;
    removeHudElement(id: string): boolean;
    clearHud(): void;
    /** Queue a fresh copy of the current gameplay level and invoke beginPlay again. */
    restartLevel(): boolean;
    /** Queue a level under Content, for example Levels/Second.gylevel. */
    loadLevel(path: string): boolean;
    getCurrentLevel(): string | null;
    /** Freeze gameplay. The script continues to tick with deltaSeconds=0 for menus. */
    setGamePaused(paused: boolean): void;
    isGamePaused(): boolean;
    setHudButton(id: string, text: string, anchor: GYHudAnchor, x: number, y: number, fontPixels: number): boolean;
    wasHudButtonPressed(id: string): boolean;
    /** Play a PCM WAV under Content, for example Audio/Jump.wav. */
    playSound(path: string): boolean;
    setSoundVolume(volume: number): boolean;
    writeSave(slot: string, value: string): boolean;
    readSave(slot: string): string | null;
    writeSetting(key: string, value: string): boolean;
    readSetting(key: string): string | null;
};
