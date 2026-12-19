#pragma once
// High-level channel operations: they combine the Store with the companion
// client, so adding or joining a channel means "queue the SET_CHANNEL command
// and remember the slot". Pure C++17: no Arduino, no heap.
//
// All four functions return -1 (or 0) on failure and never block: the radio
// command goes out on the next client.loop() once the client is Ready.

#include <stddef.h>
#include <stdint.h>

#include "core/channel_util.h"  // RandomFill, CHANNEL_KEY_LEN
#include "model/store.h"
#include "proto/client.h"

namespace cm {
namespace model {

// Why an add/join failed (all negative; a slot index is >= 0).
constexpr int kAddBad = -1;        // invalid name or not a channel link
constexpr int kAddDuplicate = -2;  // you already have this channel
constexpr int kAddFull = -3;       // no free channel slot
constexpr int kAddBusy = -4;       // the radio command queue is full, or no usable key

// Creates a private channel with a random key in the first free slot.
// Rejects invalid names and names that already exist. Returns the slot index,
// or -1 (bad name, duplicate, no free slot, RNG failure, op queue full).
int addPrivateChannel(Store& store, proto::CompanionClient& client, const char* name,
                      RandomFill rng);

// Joins a #hashtag channel (the key is SHA-256 of "#name", so anyone knowing
// the name can read it). Adds a missing '#' to the name. Returns the slot
// index, or -1 (invalid name, duplicate, no free slot, op queue full).
int joinHashtag(Store& store, proto::CompanionClient& client, const char* name);

// Joins a channel from its name and 16-byte secret key (shared by hand or in a
// message). Returns the slot index, or kAddBad (bad name), kAddDuplicate
// (a channel with this key exists), kAddFull or kAddBusy.
int joinWithKey(Store& store, proto::CompanionClient& client, const char* name,
                const uint8_t key[CHANNEL_KEY_LEN]);

// Joins the channel from a meshcore:// share link found anywhere in `text`
// (e.g. a received DM). Returns the slot index, or -1 when there is no valid
// link, the channel already exists, no slot is free, or the queue is full.
int joinFromLink(Store& store, proto::CompanionClient& client, const char* text);

// Writes the share link of channel `idx` (no region scope) into `out`.
// Returns the length written, or 0 when the slot is unused or `out` is too small.
size_t shareLink(const Store& store, uint8_t idx, char* out, size_t cap);

}  // namespace model
}  // namespace cm
