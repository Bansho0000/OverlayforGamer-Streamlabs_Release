/*
Overlay for Gamer (Streamlabs)
Copyright (C) 2026 Overlay for Gamer Contributors

SPDX-License-Identifier: GPL-2.0-or-later

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License along
with this program. If not, see <https://www.gnu.org/licenses/>
*/

#pragma once

#include "overlay-sender.hpp"
#include "strings.hpp"

#include <obs.h>

#include <memory>

namespace ofgs {

// What one channel shows and the name it has in Streamlabs.
struct ChannelInfo {
	const char *key;         // in settings.json
	const char *source_id;   // source type inside the plugin DLL
	const char *sender_name; // Spout2 sender name
	Text title;              // of the tab
	Text send_label;         // of the on/off switch
	Text how_to_add;         // shown below the settings
	Text sending_hint;       // added to the status while sending
};

extern const ChannelInfo kOverlayChannel;
extern const ChannelInfo kHistoryChannel;

// One overlay picture: a source of the plugin, its settings and its sender.
// While switched off there is no source at all, so nothing is read or drawn.
class Channel {
public:
	explicit Channel(const ChannelInfo &info);
	~Channel();

	Channel(const Channel &) = delete;
	Channel &operator=(const Channel &) = delete;

	const ChannelInfo &info() const { return info_; }
	obs_data_t *settings() const { return settings_; }

	// Replaces the settings. Only before the channel is switched on.
	void set_settings(obs_data_t *settings);

	bool enabled() const { return source_ != nullptr; }
	bool set_enabled(bool enabled);

	// Loads the skin again: it contains words of the plugin's language.
	void reload_skin();

	obs_source_t *source() const { return source_; }
	const OverlaySender *sender() const { return sender_.get(); }

private:
	const ChannelInfo &info_;
	obs_data_t *settings_ = nullptr;
	obs_source_t *source_ = nullptr;
	std::unique_ptr<OverlaySender> sender_;
};

} // namespace ofgs
