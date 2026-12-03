import { createServer } from "net";
import { DeviceManager } from "./device.ts";

const host = "0.0.0.0";
const port = 19980;

const server = createServer((socket) => {
  DeviceManager.instance.onConnection(socket);
});

server.on("error", (error: Error) => {
  console.error("TCP server error:", error);
  process.exitCode = 1;
});

server.listen(port, host, () => {
  console.log(`TCP server listening on ${host}:${port}`);
});
