#include <bits/stdc++.h>
#include <thread>
#include <mutex>
#include <atomic>
#include <chrono>
using namespace std;
using ll = long long;

struct Pos { int x=0, y=0; };

// Distancia Manhattan entre dos posiciones
int manhattan(const Pos &a, const Pos &b){ return abs(a.x - b.x) + abs(a.y - b.y); }

// ---------- Estructuras compartidas ----------
struct Monstruo {
    int id;
    atomic<int> hp;
    int dano_ataque;
    int rango_vision;
    int rango_ataque;
private:
    Pos pos;
public:
    atomic<bool> despierto{false};
    atomic<bool> vivo{true};
    mutex mtx; // protege pos
    Monstruo(int id_=0): id(id_), hp(0), dano_ataque(0), rango_vision(0), rango_ataque(0) {}

    // Accesores seguros para pos
    Pos obtener_pos() const {
        lock_guard<mutex> lg(const_cast<mutex&>(mtx));
        return pos;
    }
    void establecer_pos(const Pos &p){
        lock_guard<mutex> lg(mtx);
        pos = p;
    }
    template<typename F>
    void modificar_pos(F fn){
        lock_guard<mutex> lg(mtx);
        fn(pos);
    }
};

struct Heroe {
    int id;
    atomic<int> hp;
    int dano_ataque;
    int rango_ataque;
private:
    Pos pos;
public:
    vector<Pos> camino;
    atomic<bool> vivo{true};
    atomic<bool> activo{true};
    mutex mtx;
    Heroe(int id_=0): id(id_), hp(0), dano_ataque(0), rango_ataque(0) {}

    Pos obtener_pos() const {
        lock_guard<mutex> lg(const_cast<mutex&>(mtx));
        return pos;
    }
    void establecer_pos(const Pos &p){
        lock_guard<mutex> lg(mtx);
        pos = p;
    }
    template<typename F>
    void modificar_pos(F fn){
        lock_guard<mutex> lg(mtx);
        fn(pos);
    }
};

// Estado global de la simulacion
int ANCHO = 30, ALTO = 20;
vector<shared_ptr<Monstruo>> monstruos;
vector<shared_ptr<Heroe>> heroes;
mutex mtx_global;
atomic<bool> simulacion_terminada{false};
int TICK_MS = 120; // duración de un paso

// Funciones auxiliares de parsing
vector<string> dividir(const string &s){
    vector<string> res;
    string temp;
    istringstream iss(s);
    while(iss >> temp) res.push_back(temp);
    return res;
}

Pos parsear_par(const string &tok){
    Pos p{0,0};
    string t = tok;
    for(char &c: t) if(c=='(' || c==')' || c==',') c=' ';
    istringstream iss(t);
    iss >> p.x >> p.y;
    return p;
}

// Alerta de monstruos cercanos
void alertar_monstruos_cercanos(int id_fuente){
    if(id_fuente < 0 || id_fuente >= (int)monstruos.size()) return;
    auto fuente = monstruos[id_fuente];
    if(!fuente) return;
    Pos pos_fuente = fuente->obtener_pos();
    for(auto &m : monstruos){
        if(!m) continue;
        if(!m->vivo.load()) continue;
        if(m->despierto.load()) continue;
        Pos pos_m = m->obtener_pos();
        int d = manhattan(pos_fuente, pos_m);
        if(d <= fuente->rango_vision){
            m->despierto.store(true);
            cout << "[ALERTA] El Monstruo " << fuente->id << " alertó al Monstruo " << m->id << " (distancia="<<d<<")\n";
        }
    }
}

// Hilo de heroe
void hilo_heroe(shared_ptr<Heroe> h){
    cout << "[Héroe "<<h->id<<"] inicia en ("<<h->obtener_pos().x<<","<<h->obtener_pos().y<<") HP="<<h->hp.load()<<"\n";
    size_t paso = 0;
    while(h->vivo.load() && h->activo.load() && !simulacion_terminada.load()){
        if(h->hp.load() <= 0){
            h->vivo.store(false);
            h->activo.store(false);
            cout << "[Héroe "<<h->id<<"] ha muerto.\n";
            break;
        }

        // Buscar monstruos en rango de ataque
        vector<shared_ptr<Monstruo>> en_rango;
        Pos pos_h = h->obtener_pos();
        {
            lock_guard<mutex> lg(mtx_global);
            for(auto &m : monstruos){
                if(!m || !m->vivo.load()) continue;
                Pos pos_m = m->obtener_pos();
                int d = manhattan(pos_h, pos_m);
                if(d <= h->rango_ataque){
                    en_rango.push_back(m);
                }
            }
        }

        if(!en_rango.empty()){
            for(auto &m : en_rango){
                if(!m->vivo.load()) continue;
                int dmg = h->dano_ataque;
                int prev = m->hp.fetch_sub(dmg);
                cout << "[Héroe "<<h->id<<"] ataca al Monstruo "<<m->id<<" por "<<dmg
                     << " (HP "<<max(0, prev - dmg)<<")\n";
                if(prev - dmg <= 0){
                    m->vivo.store(false);
                    cout << "[Monstruo "<<m->id<<"] ha muerto.\n";
                }
            }
            this_thread::sleep_for(chrono::milliseconds(TICK_MS));
            continue;
        }

        // Moverse si no hay enemigos cerca
        if(paso < h->camino.size()){
            Pos destino = h->camino[paso];
            Pos actual = h->obtener_pos();
            if(actual.x == destino.x && actual.y == destino.y){
                paso++;
                continue;
            } else {
                h->modificar_pos([&](Pos &p){
                    if(p.x < destino.x) p.x++;
                    else if(p.x > destino.x) p.x--;
                    else if(p.y < destino.y) p.y++;
                    else if(p.y > destino.y) p.y--;
                    cout << "[Héroe "<<h->id<<"] se mueve a ("<<p.x<<","<<p.y<<")\n";
                });
            }
        } else {
            h->activo.store(false);
            cout << "[Héroe "<<h->id<<"] finalizó su recorrido.\n";
            break;
        }

        // Despertar monstruos si el héroe entra en su rango de visión
        {
            lock_guard<mutex> lg(mtx_global);
            Pos nueva_pos = h->obtener_pos();
            for(auto &m : monstruos){
                if(!m || !m->vivo.load()) continue;
                if(m->despierto.load()) continue;
                Pos pos_m = m->obtener_pos();
                int d = manhattan(nueva_pos, pos_m);
                if(d <= m->rango_vision){
                    m->despierto.store(true);
                    cout << "[Monstruo "<<m->id<<"] ha visto al Héroe y ha despertado (distancia="<<d<<")\n";
                    alertar_monstruos_cercanos(m->id);
                }
            }
        }

        this_thread::sleep_for(chrono::milliseconds(TICK_MS));
    }

    h->activo.store(false);
    cout << "[Héroe "<<h->id<<"] cerrando hilo.\n";
}

// Hilo de monstruo
void hilo_monstruo(shared_ptr<Monstruo> m){
    cout << "[Monstruo "<<m->id<<"] inicia en ("<<m->obtener_pos().x<<","<<m->obtener_pos().y<<") HP="<<m->hp.load()<<"\n";
    while(m->vivo.load() && !simulacion_terminada.load()){
        if(m->hp.load() <= 0){
            m->vivo.store(false);
            cout << "[Monstruo "<<m->id<<"] ha muerto.\n";
            break;
        }

        if(!m->despierto.load()){
            {
                lock_guard<mutex> lg(mtx_global);
                Pos pos_m = m->obtener_pos();
                for(auto &h : heroes){
                    if(!h->vivo.load() || !h->activo.load()) continue;
                    Pos pos_h = h->obtener_pos();
                    int d = manhattan(pos_m, pos_h);
                    if(d <= m->rango_vision){
                        m->despierto.store(true);
                        cout << "[Monstruo "<<m->id<<"] divisa al Héroe "<<h->id<<" (distancia="<<d<<") y se despierta\n";
                        alertar_monstruos_cercanos(m->id);
                        break;
                    }
                }
            }
            this_thread::sleep_for(chrono::milliseconds(TICK_MS));
            continue;
        }

        // Buscar heroe más cercano
        shared_ptr<Heroe> objetivo = nullptr;
        int mejor_d = INT_MAX;
        {
            lock_guard<mutex> lg(mtx_global);
            Pos pos_m = m->obtener_pos();
            for(auto &h : heroes){
                if(!h->vivo.load() || !h->activo.load()) continue;
                Pos pos_h = h->obtener_pos();
                int d = manhattan(pos_m, pos_h);
                if(d < mejor_d){
                    mejor_d = d;
                    objetivo = h;
                }
            }
        }

        if(!objetivo) break;

        // Atacar si está dentro del rango
        if(mejor_d <= m->rango_ataque){
            if(!objetivo->vivo.load() || !objetivo->activo.load()){
                this_thread::sleep_for(chrono::milliseconds(TICK_MS));
                continue;
            }
            int dmg = m->dano_ataque;
            int prev = objetivo->hp.fetch_sub(dmg);
            cout << "[Monstruo "<<m->id<<"] ataca al Héroe "<<objetivo->id<<" por "<<dmg
                 << " (HP "<<max(0, prev - dmg)<<")\n";
            if(prev - dmg <= 0){
                objetivo->vivo.store(false);
                objetivo->activo.store(false);
                cout << "[Héroe "<<objetivo->id<<"] ha muerto por el Monstruo "<<m->id<<"\n";
            }
            this_thread::sleep_for(chrono::milliseconds(TICK_MS));
            continue;
        }

        // Moverse hacia el heroe
        {
            Pos destino = objetivo->obtener_pos();
            m->modificar_pos([&](Pos &p){
                if(p.x < destino.x) p.x++;
                else if(p.x > destino.x) p.x--;
                else if(p.y < destino.y) p.y++;
                else if(p.y > destino.y) p.y--;
                cout << "[Monstruo "<<m->id<<"] se mueve a ("<<p.x<<","<<p.y<<") hacia el Héroe "<<objetivo->id<<"\n";
            });
        }

        {
            lock_guard<mutex> lg(mtx_global);
            alertar_monstruos_cercanos(m->id);
        }

        this_thread::sleep_for(chrono::milliseconds(TICK_MS));
    }

    cout << "[Monstruo "<<m->id<<"] cerrando hilo.\n";
}

// Parsear archivo de configuracion
bool parsear_config(const string &nombre){
    ifstream ifs(nombre);
    if(!ifs) return false;
    string linea;
    vector<string> lineas;
    while(getline(ifs, linea)){
        auto l = linea.find_first_not_of(" \t\r\n");
        if(l == string::npos) continue;
        auto r = linea.find_last_not_of(" \t\r\n");
        lineas.push_back(linea.substr(l, r - l + 1));
    }

    int cant_monstruos = 0;
    for(size_t i=0; i<lineas.size(); ++i){
        string s = lineas[i];
        auto tok = dividir(s);
        if(tok.empty()) continue;

        if(tok[0]=="GRID_SIZE" && tok.size()>=3){
            ANCHO = stoi(tok[1]);
            ALTO = stoi(tok[2]);
        } else if(tok[0]=="HERO_HP"){
            auto h = make_shared<Heroe>(0);
            h->hp.store(stoi(tok[1]));
            heroes.push_back(h);
        } else if(tok[0]=="HERO_ATTACK_DAMAGE"){
            heroes[0]->dano_ataque = stoi(tok[1]);
        } else if(tok[0]=="HERO_ATTACK_RANGE"){
            heroes[0]->rango_ataque = stoi(tok[1]);
        } else if(tok[0]=="HERO_START"){
            Pos p{stoi(tok[1]), stoi(tok[2])};
            heroes[0]->establecer_pos(p);
        } else if(tok[0]=="HERO_PATH"){
            for(size_t k=1; k<tok.size(); ++k)
                heroes[0]->camino.push_back(parsear_par(tok[k]));
        } else if(tok[0]=="MONSTER_COUNT"){
            cant_monstruos = stoi(tok[1]);
            monstruos.resize(cant_monstruos);
            for(int i=0; i<cant_monstruos; ++i)
                monstruos[i] = make_shared<Monstruo>(i);
        } else if(tok[0].rfind("MONSTER_",0)==0){
            string resto = tok[0].substr(8);
            auto pos = resto.find('_');
            if(pos==string::npos) continue;
            int idx = stoi(resto.substr(0,pos)) - 1;
            string clave = resto.substr(pos+1);
            if(idx < 0 || idx >= (int)monstruos.size()) continue;
            auto &m = monstruos[idx];
            if(clave=="HP") m->hp.store(stoi(tok[1]));
            else if(clave=="ATTACK_DAMAGE") m->dano_ataque = stoi(tok[1]);
            else if(clave=="VISION_RANGE") m->rango_vision = stoi(tok[1]);
            else if(clave=="ATTACK_RANGE") m->rango_ataque = stoi(tok[1]);
            else if(clave=="COORDS"){
                Pos p{stoi(tok[1]), stoi(tok[2])};
                m->establecer_pos(p);
            }
        }
    }

    for(size_t i=0; i<heroes.size(); ++i) heroes[i]->id = i;
    for(size_t i=0; i<monstruos.size(); ++i) monstruos[i]->id = i;
    return true;
}

int main(int argc, char** argv){
    ios::sync_with_stdio(false);
    cin.tie(nullptr);

    if(argc < 2){
        cerr << "Uso: "<<argv[0]<<" archivo_config.txt\n";
        return 1;
    }
    if(!parsear_config(argv[1])){
        cerr << "Error al abrir o leer el archivo de configuración\n";
        return 1;
    }

    cout << "Simulación iniciada. Mapa "<<ANCHO<<"x"<<ALTO<<"\n";

    vector<thread> hilos_monstruos, hilos_heroes;
    for(auto &m : monstruos) hilos_monstruos.emplace_back(hilo_monstruo, m);
    for(auto &h : heroes) hilos_heroes.emplace_back(hilo_heroe, h);

    while(true){
        bool heroe_activo=false, monstruo_vivo=false;
        for(auto &h: heroes) if(h && h->activo.load() && h->vivo.load()) heroe_activo=true;
        for(auto &m: monstruos) if(m && m->vivo.load()) monstruo_vivo=true;
        if(!heroe_activo || !monstruo_vivo) break;
        this_thread::sleep_for(chrono::milliseconds(200));
    }

    simulacion_terminada.store(true);
    for(auto &t: hilos_heroes) if(t.joinable()) t.join();
    for(auto &t: hilos_monstruos) if(t.joinable()) t.join();

    cout << "Fin.\n";
    return 0;
}
