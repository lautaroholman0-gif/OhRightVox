#pragma once
#include <JuceHeader.h>

// =====================================================================================
//  LICENCIA CON GUMROAD
//  1) En Gumroad, creá tu producto y activá "Generate a unique license key per sale".
//  2) Copiá el "Product ID" del producto y pegalo abajo, entre las comillas.
//  Mientras diga PEGAR_AQUI, el plugin NO pide licencia (queda desbloqueado).
// =====================================================================================
#define ORV_GUMROAD_PRODUCT_ID "PEGAR_AQUI"
#define ORV_MAX_ACTIVATIONS 3          // cuántas computadoras puede activar cada compra

namespace orvlic
{
    class Licensing
    {
    public:
        Licensing() : data(std::make_shared<Data>())
        {
            enabled = juce::String(ORV_GUMROAD_PRODUCT_ID) != "PEGAR_AQUI";
            auto dir = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
           #if JUCE_MAC
            dir = dir.getChildFile("Application Support");
           #endif
            file = dir.getChildFile("OhRightVox").getChildFile("license.dat");
            if (enabled) loadStored();
        }

        bool isEnabled() const  { return enabled; }
        bool isUnlocked() const { return ! enabled || data->unlocked.load(); }

        juce::String getOwner() const
        {
            const juce::ScopedLock sl(data->lock);
            return data->owner;
        }

        // Verifica la clave con Gumroad (en segundo plano) y avisa el resultado en el hilo principal.
        void activate(const juce::String& rawKey, std::function<void(bool, juce::String)> onDone)
        {
            auto d = data;
            auto f = file;
            const auto key = rawKey.trim();
            juce::Thread::launch([d, f, key, onDone]
            {
                bool ok = false;
                juce::String msg;
                if (key.isEmpty())
                    msg = "Escribi tu clave de licencia.";
                else
                {
                    const auto r = verify(key, true);
                    switch (r.status)
                    {
                        case Status::ok:
                            ok = true;
                            msg = "Licencia activada. Gracias por tu compra!";
                            store(f, key, r.email);
                            {
                                const juce::ScopedLock sl(d->lock);
                                d->owner = r.email;
                            }
                            d->unlocked = true;
                            break;
                        case Status::limit:
                            msg = "Esta clave ya se uso en el maximo de computadoras permitido.";
                            break;
                        case Status::refunded:
                            msg = "Esta compra fue reembolsada o disputada, la clave ya no es valida.";
                            break;
                        default:
                            msg = "No se pudo verificar la clave. Revisa que este bien escrita y que tengas internet.";
                            break;
                    }
                }
                juce::MessageManager::callAsync([onDone, ok, msg] { if (onDone) onDone(ok, msg); });
            });
        }

    private:
        enum class Status { ok, invalid, limit, refunded, network };
        struct Result { Status status = Status::network; juce::String email; int uses = 0; };

        struct Data
        {
            std::atomic<bool> unlocked { false };
            juce::CriticalSection lock;
            juce::String owner;
        };

        static juce::String deviceId()
        {
            auto id = juce::SystemStats::getUniqueDeviceID();
            if (id.isEmpty()) id = juce::SystemStats::getComputerName();
            return id;
        }

        static juce::String makeHash(const juce::String& key)
        {
            return juce::String::toHexString((juce::int64) (key + "|" + deviceId() + "|orv-2026").hashCode64());
        }

        static void store(const juce::File& f, const juce::String& key, const juce::String& email)
        {
            f.getParentDirectory().createDirectory();
            juce::String text;
            text << key << "\n" << email << "\n" << makeHash(key) << "\n" << juce::String(juce::Time::currentTimeMillis()) << "\n";
            f.replaceWithText(text);
        }

        static Result verify(const juce::String& key, bool increment)
        {
            Result res;
            const juce::String body = "product_id=" + juce::URL::addEscapeChars(ORV_GUMROAD_PRODUCT_ID, true)
                                    + "&license_key=" + juce::URL::addEscapeChars(key, true)
                                    + "&increment_uses_count=" + (increment ? "true" : "false");
            juce::URL url = juce::URL("https://api.gumroad.com/v2/licenses/verify").withPOSTData(body);
            auto opts = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inPostData)
                            .withConnectionTimeoutMs(10000)
                            .withHttpRequestCmd("POST")
                            .withExtraHeaders("Content-Type: application/x-www-form-urlencoded");
            std::unique_ptr<juce::InputStream> stream = url.createInputStream(opts);
            if (stream == nullptr) return res;                      // sin conexion, o clave inexistente (error 404)
            const auto json = juce::JSON::parse(stream->readEntireStreamAsString());
            if (! json.isObject()) return res;

            if (! (bool) json.getProperty("success", false)) { res.status = Status::invalid; return res; }
            const auto purchase = json.getProperty("purchase", juce::var());
            res.email = purchase.getProperty("email", juce::var()).toString();
            res.uses = (int) json.getProperty("uses", 0);
            if ((bool) purchase.getProperty("refunded", false) || (bool) purchase.getProperty("chargebacked", false)
                || (bool) purchase.getProperty("disputed", false))
            { res.status = Status::refunded; return res; }
            if (increment && res.uses > ORV_MAX_ACTIVATIONS) { res.status = Status::limit; return res; }
            res.status = Status::ok;
            return res;
        }

        void loadStored()
        {
            if (! file.existsAsFile()) return;
            juce::StringArray lines;
            lines.addLines(file.loadFileAsString());
            if (lines.size() < 4) return;
            const auto key = lines[0].trim(), email = lines[1].trim(), hash = lines[2].trim();
            const auto last = lines[3].trim().getLargeIntValue();
            if (key.isEmpty() || hash != makeHash(key)) return;      // el archivo no es de esta computadora
            data->unlocked = true;
            {
                const juce::ScopedLock sl(data->lock);
                data->owner = email;
            }
            // cada 7 dias se vuelve a chequear en segundo plano (si no hay internet, sigue funcionando)
            if (juce::Time::currentTimeMillis() - last > (juce::int64) 7 * 24 * 3600 * 1000)
            {
                auto d = data; auto f = file;
                juce::Thread::launch([d, f, key, email]
                {
                    const auto r = verify(key, false);
                    if (r.status == Status::ok) store(f, key, email);
                    else if (r.status == Status::refunded || r.status == Status::invalid)
                    {
                        d->unlocked = false;
                        f.deleteFile();
                    }
                });
            }
        }

        std::shared_ptr<Data> data;
        juce::File file;
        bool enabled = false;
    };
}
