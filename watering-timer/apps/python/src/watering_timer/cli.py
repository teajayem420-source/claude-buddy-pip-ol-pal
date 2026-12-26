import argparse
import getpass
import sys
import webbrowser

from .client import (DEFAULT_ADDRESS, SignInNeeded, Timer, TimerError, describe, light,
                     load_config, moisture, save_config)


def parser():
    p = argparse.ArgumentParser(prog="watering-timer", description="Control the watering timer over Wi-Fi.")
    c = p.add_subparsers(dest="command")
    c.add_parser("window", help="control window (default)")
    c.add_parser("float", help="small control window that stays on top")
    c.add_parser("status", help="show readings")
    c.add_parser("login", help="sign in").add_argument("address", nargs="?")
    c.add_parser("logout", help="sign out every device")
    run = c.add_parser("run", help="run a zone")
    run.add_argument("zone", type=int)
    run.add_argument("minutes", type=int, nargs="?", default=5)
    c.add_parser("stop", help="stop a zone's manual run or set time").add_argument("zone", type=int)
    c.add_parser("stop-all", help="stop everything and pause schedules")
    c.add_parser("resume", help="resume schedules")
    c.add_parser("drought", help="drought restrictions").add_argument("switch", choices=["on", "off"])
    c.add_parser("open", help="open the full app in a browser")
    return p


def zone_index(timer, number):
    count = len(timer.state()["zones"])
    if not 1 <= number <= count:
        raise TimerError("Zone must be 1 to %d" % count)
    return number - 1


def execute(a):
    command = a.command or "window"
    if command == "login":
        config = load_config()
        timer = Timer(a.address or str(config.get("address", DEFAULT_ADDRESS)))
        timer.login(getpass.getpass("Timer password for %s: " % timer.address))
        save_config({"address": timer.address, "token": timer.token})
        print("Signed in.")
        return
    timer = Timer.saved()
    if command in ("window", "float"):
        try:
            from .window import show
        except ImportError:
            raise TimerError("The window needs Tk. On Debian or Ubuntu: sudo apt install python3-tk") from None
        show(timer, floating=command == "float")
    elif command == "status":
        s = timer.state()
        print((s["clock"] or "Clock not set") + "   " + light(s) + ("   Drought rules on" if s["drought"]["on"] else ""))
        for i, z in enumerate(s["zones"], 1):
            print("%d  %-20s %4s  %s" % (i, z["name"], moisture(z), describe(z, s)))
    elif command == "run":
        timer.run(zone_index(timer, a.zone), a.minutes)
        print("Zone %d running for %d min." % (a.zone, a.minutes))
    elif command == "stop":
        timer.stop(zone_index(timer, a.zone))
        print("Zone %d stopped. Its automatic watering is still set." % a.zone)
    elif command == "stop-all":
        timer.pause(True)
        print("All valves stopped. Schedules stay paused until you resume.")
    elif command == "resume":
        timer.pause(False)
        print("Schedules resumed.")
    elif command == "drought":
        timer.drought(a.switch == "on")
        print("Drought restrictions %s." % a.switch)
    elif command == "open":
        webbrowser.open(timer.address + "/")
    elif command == "logout":
        timer.logout()
        save_config({"address": timer.address})
        print("Every device is signed out.")


def main(argv=None):
    try:
        execute(parser().parse_args(argv))
    except SignInNeeded as e:
        print(e, file=sys.stderr)
        return 2
    except (TimerError, KeyError, TypeError) as e:
        print(e if isinstance(e, TimerError) else "The timer's firmware does not match this app", file=sys.stderr)
        return 1
    except (KeyboardInterrupt, EOFError):
        return 130
    return 0
