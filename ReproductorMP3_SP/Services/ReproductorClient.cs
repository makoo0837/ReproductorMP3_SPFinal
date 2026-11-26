using System.Net.Http.Json;

namespace ReproductorMP3_SP.Services
{
    // Lo que el ESP32 responde en /estado y después de cada comando
    public record EstadoReproductor(
        string Estado,
        int Pista,
        int Total,
        string Nombre,
        int Volumen,
        int VolumenMax);

    // Habla con el servidor web del ESP32 (la dirección se configura en appsettings.json → "Esp32:Url")
    public class ReproductorClient
    {
        // Acciones permitidas y la ruta del ESP32 a la que corresponde cada una
        public static readonly Dictionary<string, string> Acciones = new()
        {
            ["play"] = "/play",
            ["pausa"] = "/pausa",
            ["stop"] = "/stop",
            ["siguiente"] = "/siguiente",
            ["anterior"] = "/anterior",
            ["subir-volumen"] = "/volumen/subir",
            ["bajar-volumen"] = "/volumen/bajar",
        };

        private readonly HttpClient _http;

        public ReproductorClient(HttpClient http)
        {
            _http = http;
        }

        public Uri? Url => _http.BaseAddress;

        public Task<EstadoReproductor?> ObtenerEstadoAsync() =>
            _http.GetFromJsonAsync<EstadoReproductor>("/estado");

        public async Task<EstadoReproductor?> EnviarAsync(string accion)
        {
            var respuesta = await _http.PostAsync(Acciones[accion], content: null);
            respuesta.EnsureSuccessStatusCode();
            return await respuesta.Content.ReadFromJsonAsync<EstadoReproductor>();
        }
    }
}
