import { Socket } from "net";
import { randomBytes } from "crypto";

interface DeviceInfo {
    id: string;
}

class Device {
    socket?: Socket;
    private input: Buffer = Buffer.alloc(0);
    private command: string = "";
    private heartbeatTimer?: ReturnType<typeof setTimeout>;

    public device_info: DeviceInfo = {
        id: "unknown",
    };

    constructor(socket: Socket) {
        this.socket = socket;
        socket.write = new Proxy(socket.write, {
            apply(target, thisArg, args) {
                console.log("socket write:", args[0]?.toString());
                return Reflect.apply(target, thisArg, args);
            },
        });
        socket.on("data", (data: Buffer) => {
            this.command += data.toString();
            this.handle_command();
        });
        socket.on("close", () => {
            if (this.heartbeatTimer) {
                clearTimeout(this.heartbeatTimer);
                this.heartbeatTimer = undefined;
            }
            DeviceManager.instance.onDisconnect(this);
        });
        this.resetHeartbeatTimeout();
    }

    handle_command() {
        while (this.command.indexOf("#") >= 0) {
            const c = this.command.slice(0, this.command.indexOf("#"));
            this.command = this.command.slice(this.command.indexOf("#") + 1);

            console.log(c);
            const spl = c.split(",");
            const fun = spl[0];
            (this as any)[fun](...spl.slice(1));
        }
    }

    i(id: string) {
        if (id == "unknown") {
            this.device_info.id = randomBytes(8).toString("hex");
            this.socket?.write(`i,${this.device_info.id}#`);
        } else {
            this.device_info.id = id;
            DeviceManager.instance.registerDevice(this);
        }
    }

    b() {
        this.resetHeartbeatTimeout();
    }

    s(status: number, vol: number, cur: number, cd: number) {
        console.log(`status: ${status}, vol: ${vol}, cur: ${cur}, cd: ${cd}`);
    }

    private resetHeartbeatTimeout() {
        if (this.heartbeatTimer) {
            this.heartbeatTimer.refresh();
        } else {
            this.heartbeatTimer = setTimeout(
                () => {
                    console.log(`heartbeat timeout: ${this.device_info.id}`);
                    this.socket?.destroy();

                    clearTimeout(this.heartbeatTimer);
                    this.heartbeatTimer = undefined;
                },
                2 * 60 * 1000,
            );
        }
    }
}

export class DeviceManager {
    private device_map: Map<string, Device> = new Map();
    private unregistered_devices: Set<Device> = new Set();
    public static instance = new DeviceManager();

    public onConnection(socket: Socket) {
        const device = new Device(socket);
        this.unregistered_devices.add(device);
    }

    public onDisconnect(device: Device) {
        this.unregistered_devices.delete(device);
        if (this.device_map.get(device.device_info.id) === device) {
            this.device_map.delete(device.device_info.id);
        }
    }

    private constructor() {}

    registerDevice(device: Device) {
        this.unregistered_devices.delete(device);
        const existingDevice = this.device_map.get(device.device_info.id);
        if (existingDevice) {
            existingDevice.socket?.destroy();
            device.device_info = existingDevice.device_info;
            this.device_map.set(device.device_info.id, device);
        } else {
            this.device_map.set(device.device_info.id, device);
        }
    }
}
