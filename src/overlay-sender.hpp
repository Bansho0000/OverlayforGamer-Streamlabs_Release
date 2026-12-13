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

#include <obs.h>

#include <atomic>
#include <cstdint>
#include <memory>

class spoutDX;

namespace ofgs {

class OverlayRenderer;

enum class SendState {
	Sending,
	NoPicture, // the source has nothing to draw (skin could not be loaded)
	TooLarge,  // larger than a GPU texture can be
	Failed,
};

// Draws one OBS source every frame and publishes it through Spout2.
class OverlaySender {
public:
	OverlaySender();
	~OverlaySender();

	OverlaySender(const OverlaySender &) = delete;
	OverlaySender &operator=(const OverlaySender &) = delete;

	// Keeps its own reference to source.
	bool start(obs_source_t *source, const char *sender_name);
	void stop();

	// Safe to call from the window thread.
	uint64_t frames_sent() const { return frames_sent_; }
	SendState state() const { return state_; }
	uint32_t width() const { return width_; }
	uint32_t height() const { return height_; }

	// The picture sent last, or nullptr. Graphics thread only.
	gs_texture_t *texture() const { return texture_; }

private:
	static void on_render(void *param, uint32_t cx, uint32_t cy);
	void render();
	SendState send_frame(uint32_t w, uint32_t h);

	obs_source_t *source_ = nullptr;
	std::unique_ptr<OverlayRenderer> renderer_;
	std::unique_ptr<spoutDX> spout_;
	gs_texture_t *texture_ = nullptr; // owned by renderer_
	bool running_ = false;

	std::atomic<uint64_t> frames_sent_{0};
	std::atomic<SendState> state_{SendState::NoPicture};
	std::atomic<uint32_t> width_{0};
	std::atomic<uint32_t> height_{0};
};

} // namespace ofgs
