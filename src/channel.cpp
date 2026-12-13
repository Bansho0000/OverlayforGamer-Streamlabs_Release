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

#include "channel.hpp"

namespace ofgs {

const ChannelInfo kOverlayChannel = {
	"overlay",          "ofg_input_overlay", "Overlay for Gamer", text::kOverlay,
	text::kSendOverlay, text::kHowToOverlay, {L"", L""},
};

// Sorts after the name above: receivers that take "the first available sender"
// keep showing the input overlay.
const ChannelInfo kHistoryChannel = {
	"history",           "ofg_input_history", "Overlay for Gamer - History", text::kHistory, text::kSendHistory,
	text::kHowToHistory, text::kHistoryHint,
};

Channel::Channel(const ChannelInfo &info) : info_(info), settings_(obs_data_create()) {}

Channel::~Channel()
{
	set_enabled(false);
	obs_data_release(settings_);
}

void Channel::set_settings(obs_data_t *settings)
{
	obs_data_addref(settings);
	obs_data_release(settings_);
	settings_ = settings;
}

bool Channel::set_enabled(bool enabled)
{
	if (enabled == this->enabled()) {
		return true;
	}
	if (!enabled) {
		sender_.reset();
		obs_source_release(source_);
		source_ = nullptr;
		return true;
	}

	// The source keeps using this settings object, so later changes made
	// through the source are visible here too.
	source_ = obs_source_create_private(info_.source_id, info_.key, settings_);
	if (!source_) {
		blog(LOG_ERROR, "[overlay-for-gamer] cannot create source %s", info_.source_id);
		return false;
	}
	sender_ = std::make_unique<OverlaySender>();
	if (!sender_->start(source_, info_.sender_name)) {
		set_enabled(false);
		return false;
	}
	blog(LOG_INFO, "[overlay-for-gamer] sending as \"%s\"", info_.sender_name);
	return true;
}

void Channel::reload_skin()
{
	if (source_) {
		// The plugin's own "reload skin" button.
		obs_properties_t *properties = obs_source_properties(source_);
		obs_property_button_clicked(obs_properties_get(properties, "reload_skin"), source_);
		obs_properties_destroy(properties);
	}
}

} // namespace ofgs
