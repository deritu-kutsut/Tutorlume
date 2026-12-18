/// tutorlume_bridge_step()
/// @desc Tutorlume bridge (file transport, protocol v1). Polled from app_event_step.
///       Active only while <working_directory>/tutorlume_bridge/enabled exists. Answers one request per call.

function tutorlume_bridge_reply(dir, rid, body)
{
	var tmp = dir + "response-" + rid + ".tmp"
	var fid = file_text_open_write(tmp)
	file_text_write_string(fid, "{\"id\":" + rid + "," + body + "}")
	file_text_close(fid)
	file_rename(tmp, dir + "response-" + rid + ".json")
}

function tutorlume_bridge_find(name)
{
	// Returns [count, first match]
	var count = 0, first = null, wanted = name;
	with (obj_timeline)
	{
		// Inside "with", "name" would be the timeline's own name variable, not the argument.
		if (display_name = wanted)
		{
			if (count = 0)
				first = id // the instance id
			count++
		}
	}
	return [count, first]
}

/// Maps the tutorial's objectType to a timeline type. Returns -1 when unknown.
function tutorlume_bridge_type(name)
{
	var n = string_lower(name);
	if (n = "" || n = "any" || n = "gameobject" || n = "actor" || n = "character")
		return e_tl_type.CHARACTER
	if (n = "cube") return e_tl_type.CUBE
	if (n = "sphere") return e_tl_type.SPHERE
	if (n = "cone") return e_tl_type.CONE
	if (n = "cylinder") return e_tl_type.CYLINDER
	if (n = "camera") return e_tl_type.CAMERA
	if (n = "point_light") return e_tl_type.POINT_LIGHT
	if (n = "spot_light") return e_tl_type.SPOT_LIGHT
	if (n = "folder") return e_tl_type.FOLDER
	if (n = "text") return e_tl_type.TEXT
	return -1
}

/// Maps "position.x" / "rotation.y" / "scale.z" to [e_value, axis index]. Returns [-1, 0] when unknown.
function tutorlume_bridge_property(prop)
{
	var parts = string_split_simple(prop);
	if (array_length(parts) != 2)
		return [-1, 0]

	var axis = -1;
	if (parts[1] = "x") axis = 0
	else if (parts[1] = "y") axis = 1
	else if (parts[1] = "z") axis = 2
	if (axis < 0)
		return [-1, 0]

	if (parts[0] = "position") return [e_value.POS_X + axis, axis]
	if (parts[0] = "rotation") return [e_value.ROT_X + axis, axis]
	if (parts[0] = "scale") return [e_value.SCA_X + axis, axis]
	return [-1, 0]
}

function string_split_simple(text)
{
	var dot = string_pos(".", text);
	if (dot = 0)
		return array(text)
	return array(string_copy(text, 1, dot - 1), string_copy(text, dot + 1, string_length(text) - dot))
}

// Editor variables are always written as app.<name>: in the C++ that CppGen generates, an unqualified name inside a plain
// script is looked up in the dynamic member table instead of the app field and reads uninitialised memory.
function tutorlume_bridge_execute(action, args)
{
	if (action = "editor.open_panel")
		return "\"ok\":true,\"error\":\"\""

	if (action = "editor.create_object")
	{
		var kind = "";
		if (ds_map_exists(args, "objectType"))
			kind = args[?"objectType"]
		var type = tutorlume_bridge_type(kind);
		if (type < 0)
			return "\"ok\":false,\"error\":\"unknown object type\""

		// Instance ids only grow: the new timelines are the ones above the previous highest id. A character also
		// spawns body part children, so the root is the lowest of the new ids.
		var highest = 0;
		with (obj_timeline)
			highest = max(highest, id)

		// "Place new objects" would start the interactive placing mode, which depends on the mouse and the 3D view
		// and crashed the app when driven from the step event. Create without it.
		var place = app.setting_place_new;
		app.setting_place_new = false
		app.bench_settings.type = type
		action_bench_create()
		app.setting_place_new = place

		var created = null;
		with (obj_timeline)
		{
			if (id > highest && (created = null || id < created))
				created = id
		}
		if (created = null)
			return "\"ok\":false,\"error\":\"no timeline was created\""

		action_tl_select_single(created)
		action_tl_name(args[?"name"])
		return "\"ok\":true,\"error\":\"\""
	}

	var ref = args[?"object"], found = tutorlume_bridge_find(ref[?"name"]);
	if (found[0] != 1)
		return "\"ok\":false,\"error\":\"object not found or ambiguous\""

	if (action = "editor.select_object")
	{
		action_tl_select_single(found[1])
		return "\"ok\":true,\"error\":\"\""
	}

	if (action = "editor.set_property")
	{
		var info = tutorlume_bridge_property(args[?"property"]);
		if (info[0] < 0)
			return "\"ok\":false,\"error\":\"unsupported property (use position|rotation|scale .x|.y|.z)\""

		action_tl_select_single(found[1])
		app.axis_edit = info[1]
		if (info[0] >= e_value.SCA_X)
			action_tl_frame_scale(real(args[?"value"]), false)
		else if (info[0] >= e_value.ROT_X)
			action_tl_frame_rot(real(args[?"value"]), false)
		else
			action_tl_frame_pos(real(args[?"value"]), false)
		return "\"ok\":true,\"error\":\"\""
	}

	return "\"ok\":false,\"error\":\"not implemented in this bridge yet\""
}

function tutorlume_bridge_step()
{
	var dir = working_directory + "tutorlume_bridge/";
	if (!file_exists(dir + "enabled"))
		return 0

	// The runtime's file_find_first ignores wildcards: list the directory and pick the first request file.
	var file = file_find_first(dir, 0), request = "";
	while (file != "")
	{
		if (string_copy(file, 1, 8) = "request-" && string_pos(".json", file) > 0)
		{
			request = file
			break
		}
		file = file_find_next()
	}
	file_find_close()
	if (request = "")
		return 0
	file = request

	// A request is one line of JSON. Do not loop on file_text_eof: in this runtime it stays false until a read fails.
	var path = dir + file;
	var fid = file_text_open_read(path);
	var text = file_text_read_string(fid);
	file_text_close(fid)
	file_delete(path)

	var req = json_decode(text);
	if (!ds_map_valid(req))
		return 0

	var rid = string(req[?"id"]), op = req[?"op"], body = "\"ok\":false,\"error\":\"unsupported op\"";

	// While assets load, the workbench and interface do not exist yet (app_startup_interface runs afterwards):
	// touching them crashes the app, so only the handshake is answered normally.
	var loading = (app.window_state = "load_assets" || app.window_state = "new_assets");

	if (loading && op = "resolve")
		body = "\"status\":\"unavailable\""
	else if (loading && op = "selection")
		body = "\"handle\":\"\""
	else if (loading && op = "get_property")
		body = "\"found\":false"
	else if (loading && op = "execute")
		body = "\"ok\":false,\"error\":\"Mine-imator is still loading\""
	else if (op = "hello")
		body = "\"ok\":true,\"app\":\"mine-imator\",\"version\":\"source-build\",\"protocol\":1"
	else if (op = "capabilities")
		body = "\"selection.read\":\"native\",\"objects.inspect\":\"native\",\"actions.execute\":\"native\""
	else if (op = "selection")
		body = "\"handle\":\"" + (app.tl_edit_amount = 1 ? string(app.tl_edit) : "") + "\""
	else if (op = "resolve")
	{
		var ref = req[?"object"], found = tutorlume_bridge_find(ref[?"name"]);
		if (found[0] = 0)
			body = "\"status\":\"not_found\""
		else if (found[0] > 1)
			body = "\"status\":\"ambiguous\""
		else
			body = "\"status\":\"found\",\"handle\":\"" + string(found[1]) + "\",\"confidence\":1"
	}
	else if (op = "has_component")
		body = "\"result\":false"
	else if (op = "get_property")
	{
		var info = tutorlume_bridge_property(req[?"property"]), tl = real(req[?"handle"]);
		if (info[0] < 0 || !instance_exists(tl))
			body = "\"found\":false"
		else
			body = "\"found\":true,\"value\":" + string(tl.value[info[0]])
	}
	else if (op = "execute")
		body = tutorlume_bridge_execute(req[?"action"], req[?"args"])

	ds_map_destroy(req)
	tutorlume_bridge_reply(dir, rid, body)
}
