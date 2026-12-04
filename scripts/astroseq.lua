-- Bulb & Astro Sequence
-- Long bulb exposures, star sequences and dark frames for the EOS 1100D.
-- Set the mode dial to M, focus manually, then use Shoot > Bulb & Astro > Run.

astro_running = false
astro_stop = false
astro_waiting_cap = false

local function wait_seconds(s, label)
    -- counts down one second at a time so the sequence can be cancelled
    for i = s, 1, -1 do
        if astro_stop then return false end
        if label then display.notify_box(string.format("%s %ds", label, i), 1100) end
        task.yield(1000)
    end
    return not astro_stop
end

local function setting(name)
    return astro_menu.submenu[name].value
end

local function total_seconds()
    local frames = setting("Frames")
    local darks = setting("Dark frames")
    local expo = setting("Exposure")
    local gap = setting("Gap between frames")
    local n = frames + darks
    return setting("Start delay") + n * expo + math.max(n - 1, 0) * gap
end

local function fmt_time(s)
    if s >= 3600 then
        return string.format("%dh%02dm", s // 3600, (s % 3600) // 60)
    elseif s >= 60 then
        return string.format("%dm%02ds", s // 60, s % 60)
    end
    return string.format("%ds", s)
end

local function shoot_series(count, kind)
    local expo = setting("Exposure")
    local gap = setting("Gap between frames")
    local screen_off = setting("Screen between frames") == "Off"
    for i = 1, count do
        if astro_stop then return false end
        display.notify_box(string.format("%s %d/%d  (%s)", kind, i, count, fmt_time(expo)), 1500)
        task.yield(1500)
        camera.bulb(expo)
        if i < count and gap > 0 then
            if screen_off then display.off() end
            local ok = wait_seconds(gap, nil)
            if screen_off then display.on() end
            if not ok then return false end
        end
    end
    return true
end

function astro_main()
    menu.close()
    if camera.mode ~= MODE.M and camera.mode ~= MODE.BULB then
        display.notify_box("Set the mode dial to M first", 3000)
        return
    end

    astro_running = true
    astro_stop = false

    local ok = wait_seconds(setting("Start delay"), "Starting in")

    if ok then
        ok = shoot_series(setting("Frames"), "Light")
    end

    local darks = setting("Dark frames")
    if ok and darks > 0 then
        beep(3)
        display.notify_box("Cap the lens, then press SET", 5000)
        astro_waiting_cap = true
        key.wait(KEY.SET)
        astro_waiting_cap = false
        if not astro_stop then
            ok = shoot_series(darks, "Dark")
        end
    end

    display.on()
    if astro_stop then
        display.notify_box("Sequence cancelled", 3000)
    else
        if setting("Beep when done") == "On" then beep(2) end
        display.notify_box("Sequence finished", 3000)
    end
    astro_running = false
    astro_stop = false
end

astro_menu = menu.new
{
    parent = "Shoot",
    name = "Bulb & Astro",
    help = "Bulb timer, star sequences and dark frames.",
    help2 = "Mode dial on M. Focus manually before starting.",
    depends_on = DEPENDS_ON.PHOTO_MODE,
    submenu =
    {
        {
            name = "Run / Stop",
            help = "Start the sequence, or cancel the one that is running.",
            help2 = "Outside the menu, SET also cancels a running sequence.",
            select = function(this)
                if astro_running then
                    astro_stop = true
                else
                    task.create(astro_main)
                end
            end,
            update = function(this)
                if astro_running then return "Running..." end
                return "Total " .. fmt_time(total_seconds())
            end,
        },
        {
            name = "Exposure",
            help = "Length of each bulb exposure.",
            help2 = "Rule of thumb for sharp stars: 500 / focal length (seconds).",
            value = 30,
            min = 1,
            max = 3600,
            unit = UNIT.TIME,
        },
        {
            name = "Frames",
            help = "Number of light frames. 1 = single bulb exposure.",
            value = 1,
            min = 1,
            max = 999,
            unit = UNIT.DEC,
        },
        {
            name = "Gap between frames",
            help = "Pause between exposures, lets the sensor cool a little.",
            value = 2,
            min = 0,
            max = 600,
            unit = UNIT.TIME,
        },
        {
            name = "Start delay",
            help = "Wait before the first exposure, so the tripod settles.",
            value = 5,
            min = 0,
            max = 300,
            unit = UNIT.TIME,
        },
        {
            name = "Dark frames",
            help = "Exposures with the lens capped, for noise subtraction.",
            help2 = "The camera beeps and waits for SET before taking them.",
            value = 0,
            min = 0,
            max = 50,
            unit = UNIT.DEC,
        },
        {
            name = "Screen between frames",
            help = "Turn the LCD off during gaps: saves battery, keeps your eyes dark-adapted.",
            choices = { "Off", "On" },
        },
        {
            name = "Beep when done",
            choices = { "On", "Off" },
        },
    },
    update = function(this)
        if astro_running then return "RUNNING" end
        return string.format("%d x %s", setting("Frames"), fmt_time(setting("Exposure")))
    end,
}

event.keypress = function(key)
    if astro_waiting_cap then return true end  -- let key.wait() see SET
    if astro_running and key == KEY.SET and not menu.visible then
        astro_stop = true
        display.on()
        display.notify_box("Stopping after this exposure...", 3000)
        return false
    end
    return true
end
