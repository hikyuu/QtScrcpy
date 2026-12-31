# Custom key mapping instructions

The key map file is in json format, and the new key map file needs to be placed in the keymap directory to be recognized by QtScrcpy.

The specific writing format of the button mapping file will be introduced below, and you can also refer to the button mapping file that comes with it.

## Key mapping script format description

### General Instructions

- `packages`（可选）: Android 应用包名数组（也兼容单个字符串），用于 QtScrcpy 按手机前台应用自动切换脚本。
  包名可通过 `adb shell dumpsys activity activities` 或 `adb shell pm list packages` 查询，
  然后在脚本顶层加入 `"packages": ["com.tencent.tmgp.sgame"]`。
  同一包名匹配多个脚本时，若当前脚本仍在候选列表中则优先保持当前脚本，否则按文件名顺序选取第一个。
  该字段只影响脚本选择，不参与键位解析；旧版脚本不加该字段仍然正常加载。
- `cursor`（可选）: 自定义映射（custom）模式下的手机端悬浮指针样式，目前支持 `"lol"`（英雄联盟端游金色指针）。
  缺省时保持原有 `accurate` 准星图案。仅在启用自定义映射时生效，普通模式仍显示默认箭头。
  使用 `"lol"` 时，无 `mouseMoveMap` 的脚本（如 MOBA）指针跟随鼠标位置显示，普通攻击
  （`KMT_MOBA_ATTACK` 键按住或方位键拖动）期间切换为红剑普攻指针，松开恢复金色指针。
- 自动切换脚本启用后，QtScrcpy 会在匹配到前台应用时加载对应脚本并自动进入自定义映射，
  离开已映射应用时自动关闭自定义映射（保留已加载脚本，回到同一应用时可直接重新启用）。
  该功能需要安装支持前台包名订阅的 `android-mouse-cursor` APK 并授予“使用情况访问”权限。

-The coordinate positions in the key map are all expressed by relative positions, and the width and height of the screen are expressed by 1, for example, the pixels of the screen are 1920x1080, then the coordinates (0.5,0.5) indicate
Taking the upper left corner of the screen as the origin, the position of the pixel coordinates (1920,1080)*(0.5,0.5)=(960,540).
    
    Or when the left mouse button clicks, the console will output the pos at this time, just use this pos directly
    ![](image/debug-keymap-pos.png)

-The key codes in the key map are represented by Qt enumerations, detailed description can be [refer to Qt documentation](https://doc.qt.io/qt-5/qt.html) (search for The key names used by Qt. can be quickly located).
-Open the following two settings in the developer options, you can easily observe the coordinates of the touch point:
![](image/display pointer position.jpg)

### Mapping type description

-switchKey: Switch the key of the custom key mapping. The default is the normal mapping. You need to use this key to switch between the normal mapping and the custom mapping.

-mouseMoveMap: mouse movement mapping, the movement of the mouse will be mapped to startPos as the starting point, and the direction of the mouse movement as the direction of the finger drag operation (after the mouse movement map is turned on, the mouse will be hidden, limiting the range of mouse movement).
Generally used to adjust the character field of vision in FPS mobile games.
    -startPos finger drag starting point
    -speedRatio mouse sensitivity of the finger dragging. The value must be at least 0.00225. The greater the value, the lower the sensitivity. The Y-axis translates with a ratio of 2.25. If this does not fit your phone screen, please use the following two settings to set individual sensitivity values.
    -speedRatioX sensitivity of the mouse X-axis. This value must be at least 0.001.
    -speedRatioY sensitivity of the mouse Y-axis. This value must be at least 0.001.
    -smallEyes The button that triggers the small eyes. After pressing this button, the mouse movement will be mapped to the finger drag operation with the smallEyes.pos as the starting point and the mouse movement direction as the movement direction

-keyMapNodes general key map, json array, all general key maps are placed in this array, map the keys of the keyboard to ordinary finger clicks.

There are several types of key mapping as follows:

-type The type of key mapping, each element in keyMapNodes needs to be specified, and can be of the following types:
    -KMT_CLICK Ordinary click, key press simulates finger press, key lift simulates finger lift
    -KMT_CLICK_TWICE Double click, key press simulates finger press and then lift, key lift simulates finger press and then lift
    - KMT_CLICK_MULTI Click multiple times. According to the delay and pos in the clickNodes array, press one key to simulate touching multiple positions
    -KMT_DRAG drag and drop, the key press is simulated as a finger press and drag a distance, the key lift is simulated as a finger lift
    -KMT_STEER_WHEEL steering wheel mapping, which is dedicated to the mapping of the steering wheel for moving characters in FPS games, requires 4 buttons to cooperate.

Description of the unique attributes of different key mapping types:

-KMT_CLICK
    -key The key code to be mapped
    -pos simulates the location of the touch
    -Whether the switchMap releases the mouse. After clicking this button, besides the default simulated touch map, whether the mouse operation is released. (You can refer to the effect of M map mapping in Peace Elite Map)

-KMT_CLICK_TWICE
    -key The key code to be mapped
    -pos Simulates the location of the touch

-KMT_CLICK_MULTI
    -delay Delay `delay` ms before simulating touch
    -pos Simulates the location of the touch

-KMT_DRAG
    -key The key code to be mapped
    -startPos Simulate the start position of touch drag
    -endPos Simulate the end position of touch drag

-KMT_STEER_WHEEL
    -centerPos steering wheel center point
    -leftKey key control in the left direction
    -rightKey Right key control
    -UpKey key control
    -downKey key control in down direction
    -leftOffset After dragging the left arrow key, drag to the leftOffset horizontally to the centerPos
    -rightOffset After pressing the right direction key, drag it to the right offset of the center to the right of the centerPos position
    -upOffset After pressing the up arrow key, drag it to the upper offset position horizontally relative to the centerPos position
    -downOffset Press the down arrow key and drag it to the downOffset position horizontally relative to the centerPos position

-KMT_MOBA_SKILL MOBA skill node with an optional quick-cast key combination
    -key Skill key code to be mapped
    -pos Position of the skill button
    -speedRatio / skillRatio Casting sensitivity
    -stopMove Whether to stop moving before casting
    -quickCast Whether the base key casts immediately without aiming drag
    -quickCastKey Optional quick-cast keyboard key; pressing it always casts immediately
    -quickCastModifier Optional modifier key, string or array of `Key_Shift`, `Key_Control`, `Key_Alt`; the modifier mask must match exactly
    -Example: `"quickCastKey": "Key_Q", "quickCastModifier": ["Key_Shift"]` makes `Shift+Q` quick cast while `Q` keeps the `quickCast` setting
