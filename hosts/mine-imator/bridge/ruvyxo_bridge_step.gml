/// ruvyxo_bridge_step()
/// @desc Ruvyxo Tutorial Engine bridge (file transport, protocol v1). Polled from app_event_step.
///       Active only while <working_directory>/ruvyxo_bridge/enabled exists. Answers one request per call.

function ruvyxo_bridge_reply(dir, rid, body)
{
	var tmp = dir + "response-" + rid + ".tmp"
	var fid = file_text_open_write(tmp)
	file_text_write_string(fid, "{\"id\":" + rid + "," + body + "}")
	file_text_close(fid)
	file_rename(tmp, dir + "response-" + rid + ".json")
}

function ruvyxo_bridge_find(name)
{
	// Returns [count, first match]
	var count = 0, first = null;
	with (obj_timeline)
	{
		if (display_name = name)
		{
			if (count = 0)
				first = id // the instance id
			count++
		}
	}
	return [count, first]
}

function ruvyxo_bridge_step()
{
	var dir = working_directory + "ruvyxo_bridge/";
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
	
	if (op = "hello")
		body = "\"ok\":true,\"app\":\"mine-imator\",\"version\":\"source-build\",\"protocol\":1"
	else if (op = "capabilities")
		body = "\"selection.read\":\"native\",\"objects.inspect\":\"native\",\"actions.execute\":\"native\""
	else if (op = "selection")
		body = "\"handle\":\"" + (tl_edit_amount = 1 ? string(tl_edit) : "") + "\""
	else if (op = "resolve")
	{
		var ref = req[?"object"], found = ruvyxo_bridge_find(ref[?"name"]);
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
		body = "\"found\":false"
	else if (op = "execute")
	{
		var action = req[?"action"], args = req[?"args"];
		if (action = "editor.select_object")
		{
			var ref = args[?"object"], found = ruvyxo_bridge_find(ref[?"name"]);
			if (found[0] != 1)
				body = "\"ok\":false,\"error\":\"object not found or ambiguous\""
			else
			{
				action_tl_select_single(found[1])
				body = "\"ok\":true,\"error\":\"\""
			}
		}
		else if (action = "editor.open_panel")
			body = "\"ok\":true,\"error\":\"\""
		else
			body = "\"ok\":false,\"error\":\"not implemented in this bridge yet\""
	}
	
	ds_map_destroy(req)
	ruvyxo_bridge_reply(dir, rid, body)
}
