KERNEL={1:'FatalExit',3:'GetVersion',4:'LocalInit',5:'LocalAlloc',6:'LocalReAlloc',7:'LocalFree',
8:'LocalLock',9:'LocalUnlock',10:'LocalSize',15:'GlobalAlloc',16:'GlobalReAlloc',
17:'GlobalFree',18:'GlobalLock',19:'GlobalUnlock',20:'GlobalSize',23:'LockSegment',
24:'UnlockSegment',30:'WaitEvent',45:'LoadModule',47:'GetModuleHandle',48:'GetModuleUsage',
49:'GetModuleFileName',50:'GetProcAddress',51:'MakeProcInstance',52:'FreeProcInstance',
57:'GetProfileInt',58:'GetProfileString',59:'WriteProfileString',60:'FindResource',
61:'LoadResource',62:'LockResource',74:'OpenFile',81:'_lclose',82:'_lread',83:'_lcreat',
84:'_llseek',85:'_lopen',86:'_lwrite',88:'lstrcpy',89:'lstrcat',90:'lstrlen',
91:'InitTask',92:'GetTempDrive',95:'LoadLibrary',96:'FreeLibrary',97:'GetTempFileName',
102:'DOS3Call',107:'SetErrorMode',127:'GetPrivateProfileInt',128:'GetPrivateProfileString',
129:'WritePrivateProfileString',131:'GetDOSEnvironment',132:'GetWinFlags',
134:'GetWindowsDirectory',135:'GetSystemDirectory',136:'GetDriveType',137:'FatalAppExit',
166:'WinExec',178:'__WINFLAGS (data)',184:'GlobalDOSAlloc',185:'GlobalDOSFree'}
USER={1:'MessageBox',5:'InitApp',6:'PostQuitMessage',7:'ExitWindows',10:'SetTimer',13:'GetTickCount',47:'IsWindow',471:'lstrcmpi',472:'AnsiNext',
12:'KillTimer',22:'SetFocus',37:'SetWindowText',39:'BeginPaint',40:'EndPaint',
41:'CreateWindow',42:'ShowWindow',53:'DestroyWindow',57:'RegisterClass',
66:'GetDC',68:'ReleaseDC',81:'FillRect',85:'DrawText',87:'DialogBox',104:'MessageBeep',
107:'DefWindowProc',108:'GetMessage',109:'PeekMessage',110:'PostMessage',111:'SendMessage',
113:'TranslateMessage',114:'DispatchMessage',118:'RegisterWindowMessage',
124:'UpdateWindow',173:'LoadCursor',174:'LoadIcon',176:'LoadString',
179:'GetSystemMetrics',232:'SetWindowPos',286:'GetDesktopWindow',403:'UnregisterClass',
420:'wsprintf'}
TAB={'KERNEL':KERNEL,'USER':USER,'GDI':{},'KEYBOARD':{}}
def name(t):
    m,_,o=t.partition('.')
    if o.isdigit() and int(o) in TAB.get(m,{}): return '%s.%s'%(m,TAB[m][int(o)])
    return t+'  <unresolved>'
