-- Registered here and not in the module, because /reload scripts clears the
-- creature events and does not load the modules again.
local taskboardLogin = CreatureEvent("TaskboardLogin")

function taskboardLogin.onLogin(player)
	local taskboard = rawget(_G, "Taskboard")
	if not taskboard then
		return true
	end
	return taskboard.lifecycle.onLogin(player)
end

taskboardLogin:register()
