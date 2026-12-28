interface GYGameScript {
    beginPlay?(): void;
    tick?(deltaSeconds: number): void;
}

declare const GYEngine: {
    registerGame(game: GYGameScript): void;
    setActorRotation(name: string, pitch: number, yaw: number, roll: number): boolean;
};
