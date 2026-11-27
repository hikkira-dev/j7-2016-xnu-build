# Сборка XNU для SM‑J710F

Распакуйте архив в пустой репозиторий GitHub, сохранив каталог `.github`. Когда файлы появятся в основной ветке, откройте **Actions → Build J710F ARMv7 XNU → Run workflow**. Для публичных репозиториев стандартный macOS-раннер бесплатный.

При успешной сборке скачайте артефакт `j710f-armv7-xnu` со страницы запуска. В нём лежат ядро и SHA‑256. При ошибке скачайте `xnu-build-log`. Ядро из архива используется для подготовки тестового BOOT на Windows.

Сборка использует зафиксированные ревизии [ios-on7xelte](https://github.com/hoaan1911/ios-on7xelte/tree/a264409e00c600085149cc69bfa70560f01d4651) и [darwin-xnu-build](https://github.com/blacktop/darwin-xnu-build/tree/663906528d1cd5ea8fde7de6f16de73db9511549).
