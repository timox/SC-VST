import json
def client(pid,name,slot,i,o): return {"pid":pid,"processName":name,"routingInstance":slot,"routingProcessStart":"133","inputChannels":i,"outputChannels":o}
def route(id,s,d): return {"id":id,"sourceEndpointId":s,"destinationEndpointId":d,"gainDb":0,"mute":False}
P="com.timoxvasio.scfx.vst.abc."
state={
 "configurationRevision":7,
 "engine":{"physicalDriverId":"asio:rme","sampleRate":48000,"bufferFrames":256},
 "capabilities":{"wasapiProcessLoopback":True},
 "virtualDrivers":[{"id":"TimoxVasio","clients":[
   client(100,"Renoise.exe","slot1",[1,2,3,4],[1,2,3,4]),
   client(200,"scfx-relay.exe","slot9",[1,2],[1,2]),
   client(300,"Bitwig.exe","slot2",[1,2,3],[1,2]),
   client(400,"scsynth.exe","slot9",[1,2],[1,2]),
   client(500,"Reaper.exe","",[3,4,5,6],[1,2,5,6])]}],
 "physicalDrivers":[
   {"id":"asio:rme","name":"RME","inputEndpoints":[{"id":"phys:in:1","channel":1,"name":"Mic"},{"id":"phys:in:2","channel":2,"name":"Mic R"},{"id":"phys:in:4","channel":4,"name":"x"}],
    "outputEndpoints":[{"id":"phys:out:1","channel":1,"name":"Main"},{"id":"phys:out:2","channel":2,"name":"Main R"},{"id":"phys:out:3","channel":3,"name":"Odd"}]},
   {"id":"asio:other","name":"Other","inputEndpoints":[{"id":"x","channel":1},{"id":"y","channel":2}]}],
 "wasapiBridges":[
   {"id":"spotify","inputEndpoints":[{"id":"wasapi:spotify:input:1","channel":1,"name":"L"},{"id":"wasapi:spotify:input:2","channel":2,"name":"R"}],"outputEndpoints":[]},
   {"id":"scfx_abc_55_9","inputEndpoints":[{"id":"own","channel":1},{"id":"own2","channel":2}]}],
 "windowsAudioApplications":[{"processId":555,"imagePath":"C:\\a.exe","creationTime":"777","displayName":"Lecteur"},{"processId":100,"imagePath":"C:\\r.exe","creationTime":"1","displayName":"Owner"}],
 "configuredRoutes":[route("user.a","phys:in:1","elsewhere:1")],
 "routes":[route("user.a","phys:in:1","elsewhere:1")],
 "configuredWasapiBridges":[{"id":"spotify","processCreationTime":"1","processImagePath":"s.exe"}]}
json.dump(state,open("state.json","w"),indent=1)
