-- Step into greet to inspect a local variable and a table.
local function greet(person)
    local message = "Hello, " .. person.name
    return message .. "!"
end

local user = { name = arg[1] or "LuaIDE" }
local text = greet(user)
print(text)
