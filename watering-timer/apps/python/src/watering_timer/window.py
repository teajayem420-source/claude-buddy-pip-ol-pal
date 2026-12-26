"""Control window. With floating=True it is small and stays above other windows."""
import queue
import threading
import tkinter as tk
from tkinter import ttk

from .client import TimerError, describe, light, moisture


class Window:
    def __init__(self, root, timer, floating):
        self.root, self.timer, self.floating = root, timer, floating
        self.results = queue.Queue()
        self.jobs = queue.Queue()
        self.state = None
        self.rows = []
        self.busy = False
        root.title("Watering timer")
        if floating:
            root.attributes("-topmost", True)
        self.box = ttk.Frame(root, padding=10)
        self.box.pack(fill="both", expand=True)
        self.top = ttk.Label(self.box, text="Connecting...")
        self.top.grid(row=0, column=0, columnspan=4, sticky="w", pady=(0, 6))
        self.box.columnconfigure(2, weight=1)
        foot = ttk.Frame(self.box)
        foot.grid(row=50, column=0, columnspan=4, sticky="w", pady=(8, 0))
        self.all = ttk.Button(foot, text="Stop all", command=self.toggle_all)
        self.dry = ttk.Button(foot, text="Drought", command=self.toggle_drought)
        self.all.pack(side="left")
        self.dry.pack(side="left", padx=6)
        self.note = ttk.Label(self.box, text="", wraplength=360)
        self.note.grid(row=51, column=0, columnspan=4, sticky="w", pady=(6, 0))
        # One worker thread does all network calls, in order, so Tk never blocks.
        threading.Thread(target=self.work, daemon=True).start()
        self.poll()
        self.pump()

    def work(self):
        while True:
            action, message = self.jobs.get()
            try:
                if action:
                    action()
                self.results.put((self.timer.state(), message, None))
            except TimerError as e:
                # A refused action is not a lost connection: try to read the state too.
                state = None
                if action:
                    try:
                        state = self.timer.state()
                    except TimerError:
                        pass
                self.results.put((state, None, str(e)))

    def poll(self):
        if self.jobs.empty():
            self.jobs.put((None, None))
        self.root.after(2000, self.poll)

    def act(self, action, message):
        self.busy = True
        self.buttons()
        self.jobs.put((action, message))

    def pump(self):
        try:
            while True:
                state, message, error = self.results.get_nowait()
                if message or error:
                    self.busy = False
                    self.note.configure(text=message or error)
                self.state = state
                try:
                    self.show()
                except (KeyError, TypeError):
                    self.state = None
                    self.top.configure(text="The timer's firmware does not match this app")
                self.buttons()
        except queue.Empty:
            pass
        self.root.after(100, self.pump)

    def show(self):
        s = self.state
        if s is None:
            self.top.configure(text="Not connected: old readings")
            return
        self.top.configure(text=(s["clock"] or "Clock not set") + "   " + light(s))
        while len(self.rows) < len(s["zones"]):
            i = len(self.rows)
            labels = [ttk.Label(self.box) for _ in range(3)]
            for c, label in enumerate(labels):
                label.grid(row=i + 1, column=c, sticky="w", padx=(0, 10), pady=2)
            button = ttk.Button(self.box, command=lambda i=i: self.toggle_zone(i))
            button.grid(row=i + 1, column=3, sticky="e")
            self.rows.append((labels, button))
        for z, (labels, button) in zip(s["zones"], self.rows):
            text = describe(z, s)
            labels[0].configure(text=z["name"])
            labels[1].configure(text=moisture(z))
            labels[2].configure(text="on" if z["open"] and self.floating else "" if self.floating else text)
            button.configure(text="Stop" if z["manual"] or z["job"] else "Watering" if z["open"] else "Run 5 min")
        self.all.configure(text="Resume" if s["paused"] else "Stop all")
        self.dry.configure(text="Drought: on" if s["drought"]["on"] else "Drought: off")

    def buttons(self):
        ready = self.state is not None and not self.busy
        for b in (self.all, self.dry):
            b.configure(state="normal" if ready else "disabled")
        # Stop all is the one control that stays live while another action is pending.
        if self.state is not None and not self.state.get("paused"):
            self.all.configure(state="normal")
        for i, (_, b) in enumerate(self.rows):
            z = self.state["zones"][i] if ready and i < len(self.state["zones"]) else None
            live = z is not None and (z["manual"] or z["job"] or not z["open"])
            b.configure(state="normal" if live else "disabled")

    def toggle_zone(self, i):
        z = self.state["zones"][i]
        if z["manual"] or z["job"]:
            self.act(lambda: self.timer.stop(i), z["name"] + " stopped. Its automatic watering is still set.")
        else:
            self.act(lambda: self.timer.run(i, 5), z["name"] + " running for 5 minutes.")

    def toggle_all(self):
        on = not self.state["paused"]
        self.act(lambda: self.timer.pause(on), "All valves stopped. Schedules are paused." if on else "Schedules resumed.")

    def toggle_drought(self):
        on = not self.state["drought"]["on"]
        self.act(lambda: self.timer.drought(on), "Drought restrictions %s." % ("on" if on else "off"))


def show(timer, floating=False):
    try:
        root = tk.Tk()
    except tk.TclError:
        raise TimerError("No screen available for a window. Try: watering-timer status") from None
    Window(root, timer, floating)
    root.mainloop()
