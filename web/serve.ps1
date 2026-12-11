# Tiny local web server for the Kickoff browser build (no installs needed).
# Browsers refuse to run WebAssembly from file://, so the game has to come from http://localhost.
param([int]$Port = 8080, [string]$Root = (Join-Path $PSScriptRoot "dist"))

$mime = @{ ".html"="text/html"; ".js"="text/javascript"; ".wasm"="application/wasm"; ".data"="application/octet-stream";
           ".ogg"="audio/ogg"; ".png"="image/png"; ".ico"="image/x-icon" }
$listener = [System.Net.HttpListener]::new()
$listener.Prefixes.Add("http://localhost:$Port/")
$listener.Start()
Write-Host "Kickoff is running at http://localhost:$Port/  - close this window to stop."
Start-Process "http://localhost:$Port/"
try {
    while ($listener.IsListening) {
        $ctx = $listener.GetContext()
        $path = [Uri]::UnescapeDataString($ctx.Request.Url.AbsolutePath.TrimStart('/'))
        if ($path -eq "") { $path = "index.html" }
        $file = Join-Path $Root $path
        if ((Test-Path $file -PathType Leaf) -and ((Resolve-Path $file).Path.StartsWith((Resolve-Path $Root).Path))) {
            $bytes = [System.IO.File]::ReadAllBytes($file)
            $ext = [System.IO.Path]::GetExtension($file).ToLower()
            $ctx.Response.ContentType = $(if ($mime.ContainsKey($ext)) { $mime[$ext] } else { "application/octet-stream" })
            $ctx.Response.ContentLength64 = $bytes.Length
            $ctx.Response.OutputStream.Write($bytes, 0, $bytes.Length)
        } else {
            $ctx.Response.StatusCode = 404
        }
        $ctx.Response.Close()
    }
} finally { $listener.Stop() }
