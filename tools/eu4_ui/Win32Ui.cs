// Win32 helpers for the UI verification harness (tools/eu4_ui/ui_session.ps1): find a process's windows, accept a
// message box, bring a window forward, capture its client area and send mouse and keyboard input in client coordinates.
// Shared by the EU4 and Mercator sessions so both are captured and driven the same way.
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;

public static class Win32Ui {
	delegate bool EnumProc(IntPtr hwnd, IntPtr lparam);
	[DllImport("user32.dll")] static extern bool EnumWindows(EnumProc proc, IntPtr lparam);
	[DllImport("user32.dll")] static extern bool EnumChildWindows(IntPtr parent, EnumProc proc, IntPtr lparam);
	[DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr hwnd, out uint pid);
	[DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr hwnd);
	[DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetClassName(IntPtr hwnd, StringBuilder text, int max);
	[DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetWindowText(IntPtr hwnd, StringBuilder text, int max);
	[DllImport("user32.dll")] static extern IntPtr SendMessage(IntPtr hwnd, uint msg, IntPtr w, IntPtr l);
	[DllImport("user32.dll")] static extern bool PostMessage(IntPtr hwnd, uint msg, IntPtr w, IntPtr l);
	[DllImport("user32.dll")] static extern bool SetForegroundWindow(IntPtr hwnd);
	[DllImport("user32.dll")] static extern bool ShowWindow(IntPtr hwnd, int cmd);
	[DllImport("user32.dll")] static extern bool GetClientRect(IntPtr hwnd, out RECT rect);
	[DllImport("user32.dll")] static extern bool ClientToScreen(IntPtr hwnd, ref POINT point);
	[DllImport("user32.dll")] static extern bool SetCursorPos(int x, int y);
	[DllImport("user32.dll")] static extern uint SendInput(uint count, INPUT[] inputs, int size);
	[DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
	[DllImport("user32.dll")] static extern bool SetWindowPos(IntPtr hwnd, IntPtr after, int x, int y, int cx, int cy, uint flags);
	[DllImport("user32.dll")] static extern int GetDlgCtrlID(IntPtr hwnd);
	[DllImport("user32.dll")] static extern bool SetProcessDPIAware();

	[StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
	[StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
	[StructLayout(LayoutKind.Sequential)] struct MOUSEINPUT { public int dx, dy; public uint data, flags, time; public IntPtr extra; }
	[StructLayout(LayoutKind.Sequential)] struct KEYBDINPUT { public ushort vk, scan; public uint flags, time; public IntPtr extra; }
	[StructLayout(LayoutKind.Explicit)] struct INPUTUNION { [FieldOffset(0)] public MOUSEINPUT mi; [FieldOffset(0)] public KEYBDINPUT ki; }
	[StructLayout(LayoutKind.Sequential)] struct INPUT { public uint type; public INPUTUNION u; }

	static Win32Ui() { SetProcessDPIAware(); }

	public static List<IntPtr> TopWindows(int pid) {
		var found = new List<IntPtr>();
		EnumWindows((h, l) => { uint p; GetWindowThreadProcessId(h, out p); if(p == (uint)pid && IsWindowVisible(h)) found.Add(h); return true; }, IntPtr.Zero);
		return found;
	}
	public static string ClassOf(IntPtr h) { var s = new StringBuilder(256); GetClassName(h, s, 256); return s.ToString(); }
	public static string TextOf(IntPtr h) { var s = new StringBuilder(1024); GetWindowText(h, s, 1024); return s.ToString(); }

	// The text of a message box (#32770) and its static children, for the log.
	public static string DialogText(IntPtr dialog) {
		var text = new StringBuilder(TextOf(dialog));
		EnumChildWindows(dialog, (h, l) => { if(ClassOf(h) == "Static") text.Append(" | ").Append(TextOf(h)); return true; }, IntPtr.Zero);
		return text.ToString();
	}
	// Presses the dialog's OK/Yes (IDOK 1, IDYES 6) or else its first button; returns the button's text.
	public static string AcceptDialog(IntPtr dialog) {
		IntPtr chosen = IntPtr.Zero, first = IntPtr.Zero;
		EnumChildWindows(dialog, (h, l) => {
			if(ClassOf(h) != "Button") return true;
			if(first == IntPtr.Zero) first = h;
			int id = GetDlgCtrlID(h);
			if(id == 1 || id == 6) { chosen = h; return false; }
			return true;
		}, IntPtr.Zero);
		if(chosen == IntPtr.Zero) chosen = first;
		if(chosen == IntPtr.Zero) { PostMessage(dialog, 0x0010 /*WM_CLOSE*/, IntPtr.Zero, IntPtr.Zero); return "(closed)"; }
		string label = TextOf(chosen);
		SendMessage(chosen, 0x00F5 /*BM_CLICK*/, IntPtr.Zero, IntPtr.Zero);
		return label;
	}

	public static void Front(IntPtr h) { ShowWindow(h, 9 /*SW_RESTORE*/); SetForegroundWindow(h); Thread.Sleep(150); }
	public static bool IsFront(IntPtr h) { return GetForegroundWindow() == h; }
	public static void Place(IntPtr h, int x, int y) { SetWindowPos(h, IntPtr.Zero, x, y, 0, 0, 0x0001 /*NOSIZE*/ | 0x0004 /*NOZORDER*/); }
	[DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr hwnd, out RECT rect);
	// Moves the window to (x, y) and sizes it so its client area is width x height (the frame measured, not assumed).
	public static void SizeClient(IntPtr h, int x, int y, int width, int height) {
		RECT outer; GetWindowRect(h, out outer);
		var c = Client(h);
		int frameX = (outer.Right - outer.Left) - c.Width, frameY = (outer.Bottom - outer.Top) - c.Height;
		SetWindowPos(h, IntPtr.Zero, x, y, width + frameX, height + frameY, 0x0004 /*NOZORDER*/);
	}

	public static Rectangle Client(IntPtr h) {
		RECT r; GetClientRect(h, out r);
		var p = new POINT(); ClientToScreen(h, ref p);
		return new Rectangle(p.X, p.Y, r.Right - r.Left, r.Bottom - r.Top);
	}
	// The client area as on screen (the window must be in front and unobscured; DirectX/OpenGL content is captured).
	public static void Capture(IntPtr h, string path) {
		var c = Client(h);
		using(var bmp = new Bitmap(c.Width, c.Height, PixelFormat.Format24bppRgb)) {
			using(var g = Graphics.FromImage(bmp)) g.CopyFromScreen(c.Left, c.Top, 0, 0, c.Size);
			bmp.Save(path, ImageFormat.Png);
		}
	}

	static void Mouse(uint flags, uint data = 0) {
		var i = new INPUT[1]; i[0].type = 0; i[0].u.mi.flags = flags; i[0].u.mi.data = data;
		SendInput(1, i, Marshal.SizeOf(typeof(INPUT)));
	}
	public static void MoveTo(IntPtr h, int x, int y) { var c = Client(h); SetCursorPos(c.Left + x, c.Top + y); }
	// button: left/right/middle; holdMs: time between press and release.
	public static void Click(IntPtr h, int x, int y, string button, int holdMs) {
		MoveTo(h, x, y); Thread.Sleep(40);
		uint down = button == "right" ? 0x0008u : button == "middle" ? 0x0020u : 0x0002u;
		Mouse(down); Thread.Sleep(holdMs); Mouse(down << 1);
	}
	public static void Press(string button) { Mouse(button == "right" ? 0x0008u : button == "middle" ? 0x0020u : 0x0002u); }
	public static void Release(string button) { Mouse(button == "right" ? 0x0010u : button == "middle" ? 0x0040u : 0x0004u); }
	public static void Wheel(IntPtr h, int x, int y, int notches) { MoveTo(h, x, y); Thread.Sleep(40); Mouse(0x0800, unchecked((uint)(notches * 120))); }
	public static void Key(ushort vk, bool up) {
		var i = new INPUT[1]; i[0].type = 1; i[0].u.ki.vk = vk; i[0].u.ki.flags = up ? 2u : 0u;
		SendInput(1, i, Marshal.SizeOf(typeof(INPUT)));
	}
}
