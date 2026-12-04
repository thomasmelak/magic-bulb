import sys, lupa
L = lupa.LuaRuntime()
src = open(sys.argv[1]).read()
L.execute(r'''
log = {}
function L(s) log[#log+1]=s end
MODE={M=3,BULB=4,MOVIE=20}; KEY={SET=1}; UNIT={TIME=1,DEC=2}; DEPENDS_ON={PHOTO_MODE=1}
camera={mode=3, bulb=function(s) L("BULB "..s) end}
display={notify_box=function(t) L("BOX "..t) end, on=function() L("ON") end, off=function() L("OFF") end}
task={yield=function(ms) end, create=function(f) f() end}
key={wait=function(k) L("WAIT SET") end}
beep=function(n) L("BEEP "..(n or 1)) end
event={}
menu={visible=false, close=function() end, new=function(def)
  local m={submenu={}}
  for _,e in ipairs(def.submenu) do
    e.value = e.value or (e.choices and e.choices[1]) or 0
    m.submenu[e.name]=e
  end
  m.update=def.update
  return m end}
''')
L.execute(src)
g=L.globals()
def setv(n,v): g.astro_menu.submenu[n].value=v
setv("Frames",3); setv("Exposure",20); setv("Gap between frames",2); setv("Start delay",3); setv("Dark frames",2)
print("menu:", g.astro_menu.update(g.astro_menu), "|", g.astro_menu.submenu["Run / Stop"].update(None))
g.astro_menu.submenu["Run / Stop"].select(None)
print(list(g.log.values()))
print("handler while idle:", g.event.keypress(1))
