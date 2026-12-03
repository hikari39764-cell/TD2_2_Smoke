#pragma once

#include "BossIntroSmoke.h"
#include "BossIntroSmokeFeed.h"

namespace Project_TD2_2::BossIntroSmokeDetail {

using BossIntroSmokeFeed::Feed;

void Streak(HIKARI::WorldView& world, const Feed& feed, BossIntro& intro, float seconds);
void EyeFire(HIKARI::WorldView& world, const Feed& feed, BossIntro& intro);
void ArmorCues(const Feed& feed, BossIntro& intro);

void TipDomain(HIKARI::WorldView& world, BossIntro& intro);
void FistSmoke(HIKARI::WorldView& world, const Feed& feed, BossIntro& intro, float seconds);
void Seep(const Feed& feed, const BossIntro& intro);
void Gather(const Feed& feed, const BossIntro& intro);
void Draw(const Feed& feed, const Boss& boss, const BossBody& bodyLook, BossIntro& intro);
void TipWind(const Feed& feed, const BossIntro& intro, float low, float wide, float back,
             uint32_t channels = FluidChannels::kIntroSmoke);

void Backdrop(const Feed& feed, const BossIntro& intro);
void DisperseFlow(const Feed& feed, const BossIntro& intro, float strength);
void Disperse(const Feed& feed, BossIntro& intro);
void Clear(const Feed& feed, const BossIntro& intro, float rate);
void Ambient(const Feed& feed, const BossIntro& intro);

} // namespace Project_TD2_2::BossIntroSmokeDetail
