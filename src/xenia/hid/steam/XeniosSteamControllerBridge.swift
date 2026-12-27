import Foundation

// Bridges SteamControllerKit (2026 Steam Controller over Bluetooth LE) to
// XeniOS's C input bridge in xenios_steam_controller.cc.

private func xeniosSteamButtonCode(_ button: SteamGamepadButton) -> Int32 {
    switch button {
    case .south: return 0
    case .east: return 1
    case .west: return 2
    case .north: return 3
    case .leftBumper: return 4
    case .rightBumper: return 5
    case .leftStick: return 6
    case .rightStick: return 7
    case .menu: return 8
    case .view: return 9
    case .guide: return 10
    case .quickAccess: return 11
    case .dpadUp: return 12
    case .dpadDown: return 13
    case .dpadLeft: return 14
    case .dpadRight: return 15
    }
}

private final class XeniosSteamBridge: SteamGamepadBridge {
    func setButton(_ button: SteamGamepadButton, pressed: Bool, slot: Int) {
        XeniosSteamControllerSetButton(Int32(slot), xeniosSteamButtonCode(button), pressed ? 1 : 0)
    }

    func setLeftStick(x: Float, y: Float, slot: Int) {
        XeniosSteamControllerSetLeftStick(Int32(slot), x, y)
    }

    func setRightStick(x: Float, y: Float, slot: Int) {
        XeniosSteamControllerSetRightStick(Int32(slot), x, y)
    }

    func setTriggers(left: Float, right: Float, slot: Int) {
        XeniosSteamControllerSetTriggers(Int32(slot), left, right)
    }

    func sendFullState(_ state: SteamGamepadState, slot: Int) {
        for button in SteamGamepadButton.allCases {
            setButton(button, pressed: state.pressed.contains(button), slot: slot)
        }
        setLeftStick(x: state.leftStick.x, y: state.leftStick.y, slot: slot)
        setRightStick(x: state.rightStick.x, y: state.rightStick.y, slot: slot)
        setTriggers(left: state.leftTrigger, right: state.rightTrigger, slot: slot)
    }
}

private var xeniosSteamCenter: SteamControllerCenter?
// The kit holds bridges weakly, so keep a strong reference here.
private var xeniosSteamBridge: XeniosSteamBridge?

@_cdecl("XeniosSteamControllerStart")
public func XeniosSteamControllerStart() {
    let start = {
        guard xeniosSteamCenter == nil else { return }
        let center = SteamControllerCenter()
        let bridge = XeniosSteamBridge()
        // GCVirtualController can't carry the D-pad, Menu, View or stick
        // clicks, so feed SDL a virtual gamepad from the samples instead.
        center.publishExtendedGamepad = false
        center.addBridge(bridge)
        center.onControllersChange = { controllers in
            var mask: Int32 = 0
            for controller in controllers where controller.sdlSlot >= 0 && controller.sdlSlot < 4 {
                mask |= Int32(1 << controller.sdlSlot)
            }
            XeniosSteamControllerSetConnectedMask(mask)
            // Slots are renumbered when a pad disconnects, and the kit releases
            // the departed pad's old slot. Re-send every remaining pad's full
            // state so held buttons and axes follow it to its new slot.
            for controller in controllers where controller.sdlSlot >= 0 && controller.sdlSlot < 4 {
                bridge.sendFullState(controller.state, slot: controller.sdlSlot)
            }
        }
        xeniosSteamCenter = center
        xeniosSteamBridge = bridge
        center.start()
    }
    if Thread.isMainThread {
        start()
    } else {
        DispatchQueue.main.async(execute: start)
    }
}
