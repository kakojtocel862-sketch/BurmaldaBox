"""Точка входа для встроенного сервера на Android TV (вызывается из MainActivity через Chaquopy)."""
import asyncio, os, sys


def run(root, port=8080):
    """root — папка на устройстве, куда приложение скопировало web/ и content/ из assets."""
    import server
    from game import load_pack
    server.ROOT = root
    server.WEB = os.path.join(root, "web")
    server.PACK = load_pack(os.path.join(root, "content"))
    sys.argv = ["server.py", str(port)]
    asyncio.run(server.main())
