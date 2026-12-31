# SPDX-License-Identifier: LGPL-2.1-or-later
# Shows the real room behind the model (passthrough). The app does not get the pictures of the cameras.
extends RefCounted

var ui: Node3D
var on := false
var _color := Color.BLACK      # Background without the real room.
var xr: Object = null          # The tests set this. null: the headset.

## Gives false if the headset cannot show the real room.
func show_real(real: bool) -> bool:
	var x: Object = xr if xr != null else XRServer.primary_interface
	if real == on:
		return true
	if x == null or (real and not XRInterface.XR_ENV_BLEND_MODE_ALPHA_BLEND in x.get_supported_environment_blend_modes()):
		return false
	x.environment_blend_mode = XRInterface.XR_ENV_BLEND_MODE_ALPHA_BLEND if real else XRInterface.XR_ENV_BLEND_MODE_OPAQUE
	ui.get_viewport().transparent_bg = real
	var e: Environment = (ui.get_node("Environment") as WorldEnvironment).environment
	if real:
		_color = e.background_color
	e.background_color = Color(0, 0, 0, 0) if real else _color   # A different color would make the real room brighter.
	on = real
	return true
