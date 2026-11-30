#import <Cocoa/Cocoa.h>

// Arranca el dictado del sistema sobre el campo de texto que tiene el foco (el de comandos de OhRightVox).
// Usa el dictado de macOS: no necesita permisos especiales del DAW.
void orvStartDictation()
{
    dispatch_async (dispatch_get_main_queue(), ^{
        [NSApp sendAction: NSSelectorFromString (@"startDictation:") to: nil from: nil];
    });
}
