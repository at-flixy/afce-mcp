"""End-to-end checks over stdio, with the actual Qt renderer. No model calls."""
import argparse
import asyncio
import base64
import json
from pathlib import Path
import struct
import sys
import tempfile
from xml.etree import ElementTree as ET

from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client


ROOT = Path(__file__).resolve().parents[1]


async def check(bundle: Path, output: Path) -> None:
    params = StdioServerParameters(command=sys.executable, args=[
        "-I", "-X", "utf8", str(bundle / "afce_mcp.py"), "--workspace", str(ROOT), "--output", str(output),
    ])
    async with stdio_client(params) as streams, ClientSession(*streams) as client:
        await client.initialize()
        tools = {tool.name: tool for tool in (await client.list_tools()).tools}
        assert set(tools) == {"afce_analyze", "afce_preview", "afce_generate", "afce_open"}
        assert tools["afce_preview"].annotations.readOnlyHint
        assert not tools["afce_generate"].annotations.readOnlyHint

        async def call(name, *, fails=False, **args):
            result = await client.call_tool("afce_" + name, args)
            assert result.isError == fails, (name, result.content[0])
            if result.structuredContent:
                assert json.loads(result.content[0].text) == result.structuredContent
            return result

        cpp = {"path": "examples/positive.cpp"}
        py = {"path": str(ROOT / "examples/fragment.py")}
        js = {"path": "examples/choice.js"}
        overload = {"code": "int f(int x){return x;} double f(double y){if(y<0) return -y; return y;}"}
        partial = {"code": "int bad(){try {f();}catch(...) {return 0;}} int good(){return 9;}"}
        multiple = {"code": "int helper(){return 3;} int main(){int x=helper();return x;}"}

        async def inspect(source, function=None):
            return (await call("analyze", source=source, function=function)).structuredContent

        async def preview(source, function=None, scale=1):
            result = await call("preview", source=source, function=function, scale=scale)
            assert result.content[1].mimeType == "image/png"
            data = base64.b64decode(result.content[1].data, validate=True)
            assert data[:8] == b"\x89PNG\r\n\x1a\n"
            item = result.structuredContent["selected"]
            assert struct.unpack(">II", data[16:24]) == (item["width"], item["height"])
            return item

        # Evaluate the ten read-only scenarios against the registered behavior.
        functions = await inspect(cpp)
        a = await preview(cpp, "sumPositive")
        b = await preview(cpp, 1)
        c = await preview(py)
        d = await preview(js)
        e = await preview(overload, 0)
        f = await preview(overload, 1)
        g = await inspect(multiple)
        h = await preview(multiple, "helper")
        i = await preview(cpp, "larger", 2)
        j = await inspect({"code": "int f(){return 1; x++;}"})
        k = await inspect({"code": "int f(){x++;return 1;}"})
        failed = await call("analyze", source=partial, fails=True)
        assert failed.structuredContent["count"] == 2
        recovered = await preview(partial, 1)
        checks = [
            a["blocks"] + b["blocks"], a["blocks"] - b["blocks"],
            functions["functions"][1]["body_line"] - functions["functions"][0]["body_line"] if b["blocks"] == 3 else -1,
            c["blocks"] - d["blocks"], c["blocks"] + d["blocks"] + a["blocks"],
            f["blocks"] - e["blocks"], g["selected"]["blocks"] - h["blocks"],
            i["width"] / b["width"], k["selected"]["blocks"] - j["selected"]["blocks"],
            failed.structuredContent["count"] - recovered["blocks"],
        ]
        expected = [int(node.text) for node in ET.parse(ROOT / "tests/mcp-evaluation.xml").iter("answer")]
        assert checks == expected, (checks, expected)
        assert j["selected"]["warnings"]
        assert g["selected"]["index"] == 1
        assert (await call("preview", source=overload, function="f", fails=True)).structuredContent["count"] == 2
        assert not output.exists(), "read-only tools wrote to disk"
        print("PASS discovery, PNG preview, diagnostics and 10 read-only evaluations")

        invalid = [
            {"source": {}}, {"source": {"code": "x=1", "path": "a.py"}},
            {"source": {"path": "README.md"}}, {"source": {"code": "x" * 262145}},
            {"source": {"code": "int f(){return 0;"}}, {"source": cpp, "function": 12},
            {"source": cpp, "function": "unknown"}, {"source": cpp, "formats": ["png", "png"]},
            {"source": cpp, "formats": ["exe"]}, {"source": cpp, "function": 0, "all_functions": True},
            {"source": cpp, "scale": 4}, {"source": cpp, "formats": []},
        ]
        for args in invalid:
            await call("generate", fails=True, **args)
        await call("open", path=str(ROOT / "examples/choice.js"), fails=True)
        outside = output.parent / "external.afc"
        outside.write_text("<algorithm/>")
        await call("open", path=str(outside), fails=True)
        assert not output.exists()
        print("PASS invalid inputs and editor path restrictions")

        async def generate(source, **opts):
            return (await call("generate", source=source, **opts)).structuredContent

        batch = await generate(cpp, all_functions=True)
        assert (batch["saved"], batch["failed"], batch["next_index"]) == (2, 0, None)
        for item in batch["charts"]:
            files = item["files"]
            assert set(files) == {"afc", "svg", "png"}
            assert all(Path(name).is_relative_to(output) for name in files.values())
            root = ET.parse(files["afc"]).getroot()
            assert item["name"] in root.get("signature")
            assert len(root.findall(".//if")) == 1
            labels = [node.text for node in ET.parse(files["svg"]).iter("{http://www.w3.org/2000/svg}text")]
            assert labels.count("НАЧАЛО") == labels.count("КОНЕЦ") == 1
            if item["name"] == "larger":
                assert {"return a", "return b"} <= set(labels)
            assert Path(files["png"]).read_bytes().startswith(b"\x89PNG")
        repeat = await generate(cpp, formats=["afc"])
        assert repeat["charts"][0]["files"]["afc"] != batch["charts"][0]["files"]["afc"]
        duplicate = await generate(overload, all_functions=True, formats=["svg"])
        assert duplicate["saved"] == 2
        assert len({x["files"]["svg"] for x in duplicate["charts"]}) == 2
        partly = await generate(partial, all_functions=True)
        assert (partly["failed"], partly["saved"]) == (1, 1)
        assert "files" not in partly["charts"][0]
        assert partly["charts"][1]["name"] == "good"
        print("PASS 3 formats, unique names, overloaded functions and partial success")

        many = {"code": "\n".join(f"int f{n}(){{return {n};}}" for n in range(21))}
        first = await inspect(many)
        assert first["next_index"] == 20
        tail = (await call("analyze", source=many, start=first["next_index"])).structuredContent
        assert [r["index"] for r in first["functions"] + tail["functions"]] == list(range(21))
        indices, start = [], 0
        while start is not None:
            part = await generate(many, all_functions=True, start=start, formats=["afc"])
            assert not part["failed"]
            indices.extend(item["index"] for item in part["charts"])
            start = part["next_index"]
        assert indices == list(range(21))
        marker = output.parent / "not-executed.txt"
        snippet = {"code": f"open({str(marker)!r}, 'w').write('test')", "language": "python"}
        await generate(snippet, formats=["afc"])
        assert not marker.exists()
        for source in [py, js, {"code": 'printf("Привет, <мир>&");', "language": "c"}]:
            file = (await generate(source))["charts"][0]["files"]
            assert ET.parse(file["afc"]).getroot().tag == "algorithm"
            ET.parse(file["svg"])
        print("PASS 21 entries across pages, no source execution, C/C++/Python/JavaScript and UTF-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--bundle", type=Path, default=ROOT / "outputs/AFCE-MCP")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="AFCE MCP ") as temp:
        # macOS commonly exposes the temporary directory through /var -> /private/var.
        asyncio.run(asyncio.wait_for(check(args.bundle.resolve(), Path(temp).resolve() / "Диаграммы"), 120))
