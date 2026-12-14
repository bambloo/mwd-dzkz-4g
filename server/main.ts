import { createServer } from "net";
import { createInterface } from "readline";
import { DeviceManager } from "./device.ts";
import { startMobileServer } from "./mobile.ts";

const host = "0.0.0.0";
const port = 19980;

const server = createServer((socket) => {
    DeviceManager.instance.onConnection(socket);
});

server.on("error", (error: Error) => {
    console.error("TCP server error:", error);
    process.exitCode = 1;
});

startMobileServer()
    .then(() => {
        server.listen(port, host, () => {
            console.log(`TCP server listening on ${host}:${port}`);
        });
    })
    .catch((error) => {
        console.error("Mobile API startup failed:", error);
        process.exitCode = 1;
    });

const commands = createInterface({ input: process.stdin });
const usage = "Commands: start <device-id> [minutes 1-999], stop <device-id>";
console.log(usage);

commands.on("line", (line) => {
    const parts = line.trim().split(/\s+/);
    const [command, id, minutes] = parts;
    if (
        (command !== "start" && command !== "stop") ||
        !id ||
        (command === "stop" && parts.length !== 2) ||
        (command === "start" &&
            (parts.length > 3 ||
                (minutes !== undefined &&
                    (!/^[0-9]+$/.test(minutes) ||
                        Number(minutes) < 1 ||
                        Number(minutes) > 999))))
    ) {
        console.log(usage);
        return;
    }

    const device = DeviceManager.instance.getDevice(id);
    if (!device) {
        console.log(`Device not connected: ${id}`);
        return;
    }

    const sent =
        command === "stop"
            ? device.stopDetect()
            : minutes === undefined
              ? device.startDetect()
              : device.startTimedDetect(Number(minutes));
    console.log(
        sent
            ? "Command sent; device execution not confirmed."
            : `Device not connected: ${id}`,
    );
});
