using ReproductorMP3_SP.Services;

var builder = WebApplication.CreateBuilder(args);

// Add services to the container.
builder.Services.AddRazorPages();

// Cliente HTTP hacia el ESP32
builder.Services.AddHttpClient<ReproductorClient>(http =>
{
    var url = builder.Configuration["Esp32:Url"] ?? "http://reproductor.local";
    http.BaseAddress = new Uri(url);
    http.Timeout = TimeSpan.FromSeconds(4);
});

var app = builder.Build();

// Configure the HTTP request pipeline.
if (!app.Environment.IsDevelopment())
{
    app.UseExceptionHandler("/Error");
    // The default HSTS value is 30 days. You may want to change this for production scenarios, see https://aka.ms/aspnetcore-hsts.
    app.UseHsts();
}

app.UseHttpsRedirection();
app.UseStaticFiles();

app.UseRouting();

app.UseAuthorization();

app.MapRazorPages();

app.Logger.LogWarning("Version con control WiFi. ESP32 configurado en: {Url}", app.Configuration["Esp32:Url"] ?? "http://reproductor.local");

// ---------- API que usa la página para controlar el reproductor ----------
var api = app.MapGroup("/api/reproductor");

api.MapGet("/estado", async (ReproductorClient esp32) =>
{
    try
    {
        return Results.Ok(await esp32.ObtenerEstadoAsync());
    }
    catch (Exception ex) when (ex is HttpRequestException or TaskCanceledException)
    {
        return ErrorEsp32(esp32, ex);
    }
});

api.MapPost("/{accion}", async (string accion, ReproductorClient esp32) =>
{
    if (!ReproductorClient.Acciones.ContainsKey(accion))
        return Results.NotFound(new { error = $"Acción desconocida: {accion}" });

    try
    {
        return Results.Ok(await esp32.EnviarAsync(accion));
    }
    catch (Exception ex) when (ex is HttpRequestException or TaskCanceledException)
    {
        return ErrorEsp32(esp32, ex);
    }
});

app.Run();

// Explica en la página a qué dirección se intentó conectar y por qué falló
static IResult ErrorEsp32(ReproductorClient esp32, Exception ex)
{
    var motivo = ex is TaskCanceledException ? "no respondió a tiempo" : (ex.InnerException?.Message ?? ex.Message);
    return Results.Problem($"No se pudo contactar al ESP32 en {esp32.Url}: {motivo}", statusCode: 503);
}
