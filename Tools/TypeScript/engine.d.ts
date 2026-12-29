interface GYGameScript {
    beginPlay?(): void;
    tick?(deltaSeconds: number): void;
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

declare const GYEngine: {
    registerGame(game: GYGameScript): void;
    setActorRotation(name: string, pitch: number, yaw: number, roll: number): boolean;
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
    /** True while the controlled Pawn overlaps the named trigger. */
    isOverlappingTrigger(name: string): boolean;
};
