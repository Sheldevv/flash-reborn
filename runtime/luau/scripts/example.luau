-- Example of the intended Luau script shape (not executed yet).
-- Functions receive the shared Runtime API through global helpers.
local time = 0.0

function onStart()
    log("example.luau started")
end

function onUpdate(dt)
    time = time + dt
    if exists("Orb") then
        setProperty("Orb", "alpha", 0.55 + 0.45 * math.sin(time * 3.0))
    end
end
