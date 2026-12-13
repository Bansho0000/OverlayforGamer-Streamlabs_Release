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

#include "overlay-sender.hpp"

#include "overlay-renderer.hpp"

#include <d3d11.h>

#include <SpoutDX.h>

namespace ofgs {

namespace {

constexpr uint32_t kMaxTextureSize = 16384; // Direct3D 11

} // namespace

OverlaySender::OverlaySender() = default;

OverlaySender::~OverlaySender()
{
	stop();
}

bool OverlaySender::start(obs_source_t *source, const char *sender_name)
{
	source_ = obs_source_get_ref(source);

	obs_enter_graphics();
	renderer_ = std::make_unique<OverlayRenderer>();
	const bool ready = renderer_->create();
	if (ready) {
		// A name left behind by a crash would turn ours into "<name>_1".
		spoutSenderNames().CleanSenders();
		spout_ = std::make_unique<spoutDX>();
		spout_->OpenDirectX11(static_cast<ID3D11Device *>(gs_get_device_obj()));
		spout_->SetSenderName(sender_name);
	}
	obs_leave_graphics();
	if (!ready) {
		stop();
		return false;
	}

	obs_source_inc_showing(source_);
	obs_add_main_render_callback(on_render, this);
	running_ = true;
	return true;
}

void OverlaySender::stop()
{
	if (running_) {
		obs_remove_main_render_callback(on_render, this);
		obs_source_dec_showing(source_);
		running_ = false;
	}

	if (renderer_) {
		obs_enter_graphics();
		spout_.reset(); // also removes the sender name from the Spout list
		renderer_.reset();
		obs_leave_graphics();
	}

	obs_source_release(source_);
	source_ = nullptr;
}

// Graphics thread, 60 times per second, inside the graphics context.
void OverlaySender::on_render(void *param, uint32_t, uint32_t)
{
	static_cast<OverlaySender *>(param)->render();
}

void OverlaySender::render()
{
	const uint32_t w = obs_source_get_width(source_);
	const uint32_t h = obs_source_get_height(source_);
	width_ = w;
	height_ = h;
	texture_ = nullptr;
	state_ = send_frame(w, h);
	if (state_ == SendState::Sending) {
		++frames_sent_;
	}
}

SendState OverlaySender::send_frame(uint32_t w, uint32_t h)
{
	if (w == 0 || h == 0) {
		return SendState::NoPicture;
	}
	if (w > kMaxTextureSize || h > kMaxTextureSize) {
		return SendState::TooLarge;
	}
	gs_texture_t *texture = renderer_->render(source_, w, h);
	if (!texture) {
		return SendState::Failed;
	}
	if (!spout_->SendTexture(static_cast<ID3D11Texture2D *>(gs_texture_get_obj(texture)))) {
		return SendState::Failed;
	}
	texture_ = texture;
	return SendState::Sending;
}

} // namespace ofgs
