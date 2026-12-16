#pragma once
// Tiny procedural sound kit: no asset files needed.
namespace sfx {
void Init();      // call after InitAudioDevice()
void Shutdown();
void Update(float dt);

void Kick(float power);   // 0..1
void Bounce(float power); // 0..1
void Catch();
void Post();
void Whistle(int count = 1, bool longLast = false);

// --- crowd ---------------------------------------------------------------
void SetCrowd(bool on);
// Called every frame during a match.
// attack: 0..1 how dangerous the home team's attack is right now
// danger: 0..1 how dangerous the away team's attack on the home goal is
void SetCrowdMood(float attack, float danger);
void Goal();      // home team scores: huge roar + applause
void AwayGoal();  // the other lot scores: deflated groan
void Groan();     // "ooooh" - near miss
void Relief();    // loud relieved "aaaah" + applause after a danger is cleared
void Anthem(float delay);   // the Viking "HUH!" thunderclap (kick-off, after home goals, home win)
} // namespace sfx
