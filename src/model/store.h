#pragma once
// MeshFox data model: contacts, channels and the message ring.
// Pure C++17: no Arduino, no heap. Everything is fixed-size; the app creates
// one Store object (~40 KB, mostly .bss) and keeps it for the whole run.

#include <stddef.h>
#include <stdint.h>

#include "core/channel_util.h"  // ChannelKind, classify(), toHex()
#include "proto/frames.h"       // proto::Contact, ChannelInfo, ChannelMsg, ContactMsg, Sent
#include "model/session.h"      // Session (repeater login/status/commands)

namespace cm {
namespace model {

#ifdef MAX_CONTACTS
constexpr size_t kMaxContacts = MAX_CONTACTS;  // same limit as the MeshCore engine
#else
constexpr size_t kMaxContacts = 100;
#endif
constexpr size_t kMaxDiscovered = 16;  // nodes heard but not in the contact list
constexpr size_t kMaxChannels = 40;
constexpr size_t kMaxMessages = 128;
constexpr size_t kNameMax = 32;   // characters, plus NUL
constexpr size_t kTextMax = 160;  // characters, plus NUL
constexpr size_t kMaxUnreadConvs = kMaxChannels + kMaxContacts;

// Conversation kinds. Channel conversations use idx; direct conversations use
// the 6-byte sender pubkey prefix.
enum ConvKind : uint8_t { ConvChannel = 0, ConvDirect = 1 };

struct ConvId {
  uint8_t kind;       // ConvChannel or ConvDirect
  uint8_t idx;        // MeshCore channel index (ConvChannel only)
  uint8_t prefix[6];  // sender pubkey prefix (ConvDirect only)
};

// Send state of an outgoing message; incoming messages are always Delivered.
enum class MsgStatus : uint8_t { Pending, Sent, Delivered, Failed };

struct Contact {
  bool used;
  uint8_t pub_key[32];
  char name[kNameMax + 1];
  uint8_t type;
  uint32_t last_advert;  // seconds since epoch, 0 when unknown
  int32_t lat;           // microdegrees
  int32_t lon;           // microdegrees
  uint8_t out_path_len;
  uint8_t flags;         // MeshCore contact flags; bit 0 = favourite
  bool favorite() const { return (flags & 0x01) != 0; }
};

// A node whose advert was heard but that is not in the contact list (manual
// add mode, a type or hop limit, or the list was full).
struct Discovered {
  bool used;
  uint8_t pub_key[32];
  char name[kNameMax + 1];
  uint8_t type;
  int32_t lat;          // microdegrees
  int32_t lon;
  uint8_t path_len;     // hops in the advert's path, 0xFF when unknown
  uint32_t heard_seq;   // larger = heard more recently
};

struct ChannelSlot {
  bool used;  // false when name is empty AND secret is all zero
  char name[kNameMax + 1];
  uint8_t secret[16];
  ChannelKind kind;  // Public / Hashtag / Private
};

struct Message {
  uint16_t id;  // running id from the store; never 0, unique until it wraps
  ConvId conv;
  char sender[kNameMax + 1];
  char text[kTextMax + 1];
  uint32_t timestamp;
  int8_t snr_q4;      // SNR * 4, valid when has_snr
  bool has_snr;
  bool outgoing;      // true for messages we sent
  uint8_t path_len;   // 0xFF when not a flood route
  MsgStatus status;
  uint32_t expected_ack;  // set by markSent()
};

class Store {
 public:
  // --- Contacts -------------------------------------------------------------
  // Inserts or updates (matched by full pubkey). False when the table is full
  // and the contact is new.
  bool upsertContact(const proto::Contact& c);
  // Removes the contact with this key (and its unread entry). False when absent.
  bool removeContact(const uint8_t pub32[32]);
  // Marks the contact's route unknown (after a path reset).
  void setPathUnknown(const uint8_t pub32[32]);
  // Index of the contact whose pubkey starts with `prefix`, or -1.
  int findContactByPrefix(const uint8_t* prefix, size_t n) const;
  size_t contactCount() const;
  const Contact& contact(size_t i) const;
  // Sets the contact's flags byte (favourite). Does nothing when absent.
  void setContactFlags(const uint8_t pub32[32], uint8_t flags);
  // Set when the engine reports the contact list is full; cleared when a
  // contact is removed.
  bool contacts_full = false;

  // --- Heard but not added -----------------------------------------------------
  // Adds or refreshes a heard node; when the list is full the least recently
  // heard one is replaced. Ignored when the key is already a contact.
  void addDiscovered(const proto::Contact& c);
  bool removeDiscovered(const uint8_t pub32[32]);
  size_t discoveredCount() const;
  // i-th discovered node, most recently heard first (i < discoveredCount()).
  const Discovered& discovered(size_t i) const;

  // --- Channels -------------------------------------------------------------
  // Stores the channel in slot ci.idx. A slot with an empty name AND an
  // all-zero secret counts as unused (MeshCore sends that when a channel is
  // removed), so upsert also clears slots.
  void upsertChannel(const proto::ChannelInfo& ci);
  // Frees the slot (empty name, zero secret), deletes the channel's unread
  // entry and bumps change_counter. Old messages stay in the ring; they just
  // stop showing because the slot is unused.
  void removeChannel(uint8_t idx);
  int firstFreeChannel() const;  // idx or -1
  const ChannelSlot& channel(uint8_t idx) const;  // idx must be < kMaxChannels

  // --- Messages -------------------------------------------------------------
  // Channel text arrives as "SenderName: message"; split at the FIRST ": ".
  // Without a separator the sender is "?" and the whole text is the body.
  uint16_t addChannelMsg(const proto::ChannelMsg& m);
  // Sender is the known contact name for the prefix, else 12 hex chars.
  uint16_t addContactMsg(const proto::ContactMsg& m);
  // Returns the message id (a running counter value, never 0). It stays
  // valid until the id space wraps around.
  uint16_t addOutgoing(ConvId conv, const char* sender, const char* text, uint32_t timestamp);
  // Marks the message with this id Sent; does nothing if it already left
  // the ring.
  void markSent(uint16_t id, const proto::Sent& s);
  // Finds the outgoing message in Sent state whose expected_ack matches and
  // marks it Delivered. Ignores ack_code 0.
  void markDelivered(uint32_t ack_code);
  // Marks the message with this id Failed; does nothing if it already left
  // the ring.
  void markFailed(uint16_t id);

  // --- Unread (incoming messages only) ---------------------------------------
  void markRead(ConvId conv);
  uint32_t totalUnread() const;
  // Unread count of one conversation; 0 when it has no unread entry.
  uint32_t unreadFor(ConvId conv) const;

  // --- Iteration -------------------------------------------------------------
  // Fills out with up to max messages of one conversation, NEWEST first.
  // Returns how many were filled.
  size_t messagesFor(ConvId conv, const Message** out, size_t max) const;
  // Fills out with pointers to every message in the ring, NEWEST first.
  // Returns how many were filled. Lets the UI enumerate conversations.
  size_t messagesAll(const Message** out, size_t max) const;

  // Bumps on every change so the UI knows when to redraw.
  uint32_t change_counter = 0;
  // Bumped for each incoming (not outgoing) message.
  uint32_t incoming_counter = 0;
  // Bumped whenever the message ring or unread counts change (history save).
  uint32_t history_counter = 0;

  // --- Message history on flash ------------------------------------------------
  // Writes/reads the message ring and unread counts through the callbacks
  // (each returns false on an I/O error). loadHistory refuses a file from a
  // different layout (store untouched) and clears the history when the file
  // is cut short; sends that were still Pending come back as Failed. Call it
  // at startup, before any messages arrive.
  bool saveHistory(bool (*write)(void* ctx, const void* data, size_t len), void* ctx) const;
  bool loadHistory(bool (*read)(void* ctx, void* data, size_t len), void* ctx);

  // The repeater session (one at a time). Call touch() after changing it.
  Session session;
  void touch() { change_counter++; }
  // Contact with this 6-byte prefix, or nullptr.
  const Contact* contactByPrefix(const uint8_t prefix6[6]) const;

 private:
  struct UnreadEntry {
    ConvId conv;
    uint16_t count;
    bool used;
  };

  uint16_t pushMessage(const ConvId& conv, const char* sender, const char* text, uint32_t timestamp,
                       bool has_snr, int8_t snr_q4, uint8_t path_len, bool outgoing);
  Message* findById(uint16_t id);  // live message with this id, or nullptr
  void bumpUnread(const ConvId& conv);
  int newestSlot(size_t i) const;  // slot of the i-th newest message, -1 when none

  Contact contacts[kMaxContacts] = {};
  Discovered discovered_[kMaxDiscovered] = {};
  uint32_t discovered_seq_ = 0;
  ChannelSlot channels[kMaxChannels] = {};
  Message messages[kMaxMessages] = {};
  UnreadEntry unread[kMaxUnreadConvs] = {};
  size_t msg_count = 0;
  uint8_t msg_head = 0;  // next write slot; also the oldest when full
  uint16_t next_id = 1;  // running message id; 0 is skipped
};

}  // namespace model
}  // namespace cm