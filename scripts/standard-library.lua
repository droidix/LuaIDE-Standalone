-- SPDX-License-Identifier: Apache-2.0 OR MIT
-- Run once at build time with each bundled interpreter. Do not load project
-- modules or include the engine's typeid extension in the standard library.
local output, version = ...
assert(_VERSION == "Lua " .. version)
local names = {}
for name, value in pairs(_G) do
    if type(value) == "table" and name ~= "_G" and name ~= "arg" then
        for field, member in pairs(value) do
            if type(field) == "string" and type(member) ~= "table" then
                names[#names + 1] = name .. "." .. field
            end
        end
    elseif name ~= "typeid" then
        names[#names + 1] = name
    end
end
table.sort(names)
local file = assert(io.open(output, "w"))
assert(file:write(table.concat(names, "\n"), "\n"))
assert(file:close())
