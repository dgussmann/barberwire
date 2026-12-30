#import <AppKit/AppKit.h>

namespace bw
{
void returnKeyboardToHost();

/** After a file dialog closes, macOS gives the keyboard to the plugin's window. Hand it back to the
    host's main window, so that playing notes from the computer keyboard carries on working. */
void returnKeyboardToHost()
{
    dispatch_async (dispatch_get_main_queue(), ^{
        NSWindow* w = [NSApp mainWindow];
        if (w != nil && ! [w isKeyWindow])
            [w makeKeyWindow];
    });
}
}
