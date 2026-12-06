import { Socket } from "net";
import { randomBytes } from "crypto";

interface DeviceInfo {
    id: string;
}

class Device {
    socket?: Socket;
    private input: Buffer = Buffer.alloc(0);
    private command: string = "";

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
    }

    handle_command() {
        while (this.command.indexOf("#") >= 0) {
            const c = this.command.slice(0, this.command.indexOf("#"));
            this.command = this.command.slice(this.command.indexOf("#") + 1);

            console.log(c)
            const spl = c.split(",");
            const fun = spl[0];
            (this as any)[fun](...spl.slice(1));
        }
    }

    id(id: string) {
        if (id == "unknown") {
            this.device_info.id = randomBytes(8).toString("hex");
            this.socket?.write(`id,${this.device_info.id}#`);
        } else {
            this.device_info.id = id;
            DeviceManager.instance.registerDevice(this);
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
