# Native workspace focus and activation (isolated)

The exact previous Apple simulator job
[52196325631](https://github.com/zy839971925-zyy/Argentroom/actions/runs/52196325631)
on commit 62a98637c4016d4fa263607311a1b8f30e73a49d produced a valid
unsigned arm64 IPA (15,503,943 bytes; SHA-256
88084cd540e36fddf166e0f28924c454c083b3c0457adb20a20ac568688cd5cb).
Its actual 4 layout tests, 2 phone rotation/curve tests and 1 smallest-phone
large-text/landscape test passed. The two remaining UI assertions failed.
No phone/tablet installation or full usability claim follows from that IPA.

* iPhone 17 Pro: after tapping the workspace expand button, the recorded
  last available frame near that transition still had the outgoing
  half-height photo/inspector layout. The subsequent AX snapshot
  reported the new 603.3 pt scroll region and the native
  development button at (44, 432.3), 314×44 pt. Querying its isHittable
  then failed with an invalid activation point, before tapping the clock.
  The 0.3s spring moves the actual scroll geometry and disappearing
  photo; this is consistent with a geometry/AX transition race.
  Commit this **specific** workspace expand/collapse geometry without
  a spring, so the visible and interactive layouts update together.
  Declare the real 44pt disclosure header's center as its actual
  accessibility activation point, rather than depending on label/icon
  descendants for an activation position. Other press, disclosure and
  navigation animation remains, with Reduce Motion respected.
* iPad Pro 13-inch: at the failing hittable predicate, the screen recording
  actually showed all of Portra 400's first card above the visible system
  keyboard. A single hosted accessibility query took 7.26 seconds against
  an 8-second wait. The test subsequently selected Portra, rotated and
  dragged the inspector and retained the recipe, as its actual screenshots
  show; the previous test still failed. In the two-column wide search
  workspace, use the column for a vertical result list with a separate
  visible accessible label and stable focus. While actively typing, the
  unrelated professional controls remain stateful but are visually,
  hit-test and AX hidden. Selection restores the ordinary inspector, and
  the selected horizontal card is scrolled into view. The wide three-column
  film rail and phone layout keep their usual behavior.

The replacement test **still actually taps** the development disclosure and
both clocks, checks dormant state, and tests the real iPad stock button
while the software keyboard is open. It additionally asserts the visible
keyboard, result header, real geometry above the keyboard, selection,
rotation and resizable inspector. The wait allows an actual slow simulator
AX query (20s) rather than using coordinates, bypassing the keyboard or
removing the hittability assertion. Affected shared curve disclosure and
small-phone geometry are rechecked; no unaffected optical, pure-layout or
rotation test is repeated. All results are pending the official macOS
runner; Linux has no Swift/Xcode compiler.

Apple platform documentation:
[accessibilityActivationPoint](https://developer.apple.com/documentation/swiftui/view/accessibilityactivationpoint%28_%3A%29-10po1)
and [Transaction.disablesAnimations](https://developer.apple.com/documentation/swiftui/transaction/disablesanimations).
