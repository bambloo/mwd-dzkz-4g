import { createServer } from "net";

const host = "0.0.0.0";
const port = 19980;

const server = createServer((socket) => {
  const peer = `${socket.remoteAddress}:${socket.remotePort}`;
  console.log(`Client connected: ${peer}`);

  socket.on("data", (data: Buffer) => {
    console.log(`Received ${data.length} bytes from ${peer}: ${data.toString("hex")}`);
  });

  socket.on("error", (error: Error) => {
    console.error(`Client error (${peer}):`, error);
  });

  socket.on("close", () => {
    console.log(`Client disconnected: ${peer}`);
  });
});

server.on("error", (error: Error) => {
  console.error("TCP server error:", error);
  process.exitCode = 1;
});

server.listen(port, host, () => {
  console.log(`TCP server listening on ${host}:${port}`);
});
