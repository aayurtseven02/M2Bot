    // GMB_AGAC_V1
    // CPythonCharacterManager std::map agaci: dugum (left 0x00, parent 0x04, right 0x08,
    // color 0x0C, isnil 0x0D, key/VID 0x10, value/CInstanceBase* 0x14).
    // Oyuncu nesnesinden dugume, dugumden header'a, header'dan modul statik isaretcisine
    // ve oradan tum agaca gidilir. Tur alani player=6 / metin=2 etiketleriyle eslestirilir.
    {
        static int a_state = 0;
        static int a_try = 0;
        static std::uint64_t a_next = 0;
        static std::uintptr_t a_head = 0;
        static std::uint32_t a_type_off = 0;
        static int a_count = 0;

        auto a_heap = [](std::uintptr_t p) -> bool {
            return p >= 0x10000 && p < 0x7FFE0000u;
        };

        auto a_walk = [&](std::uintptr_t head,
                          std::vector<std::pair<std::uint32_t, std::uintptr_t>>& out,
                          std::vector<std::uintptr_t>* node_out = nullptr) -> bool {
            out.clear();
            if (node_out != nullptr) node_out->clear();
            std::uint32_t root = 0;
            if (!reader_.Read(head + 0x04, root)) return false;
            if (!a_heap(static_cast<std::uintptr_t>(root))) return false;
            std::vector<std::uintptr_t> stack;
            stack.push_back(static_cast<std::uintptr_t>(root));
            while (!stack.empty() && out.size() < 1024) {
                const std::uintptr_t node = stack.back();
                stack.pop_back();
                if (!a_heap(node)) continue;
                unsigned char flags[2] = {};
                if (!reader_.ReadBytes(node + 0x0C, flags, 2)) continue;
                if (flags[1] != 0) continue;
                std::uint32_t key = 0;
                std::uint32_t value = 0;
                if (!reader_.Read(node + 0x10, key)) continue;
                if (!reader_.Read(node + 0x14, value)) continue;
                if (!a_heap(static_cast<std::uintptr_t>(value))) continue;
                out.push_back({key, static_cast<std::uintptr_t>(value)});
                if (node_out != nullptr) node_out->push_back(node);
                std::uint32_t left = 0;
                std::uint32_t right = 0;
                if (reader_.Read(node + 0x00, left) && a_heap(static_cast<std::uintptr_t>(left))) {
                    stack.push_back(static_cast<std::uintptr_t>(left));
                }
                if (reader_.Read(node + 0x08, right) && a_heap(static_cast<std::uintptr_t>(right))) {
                    stack.push_back(static_cast<std::uintptr_t>(right));
                }
            }
            return !out.empty();
        };

        if (a_state == 0 && position_base_ != 0 && a_try < 4 && TickMs() >= a_next) {
            ++a_try;
            a_next = TickMs() + 8000;
            const std::uint64_t t0 = TickMs();
            std::vector<std::uint8_t> buf(0x10000, 0);
            std::uintptr_t cur = 0x10000;
            while (cur < 0x7FFE0000u && a_head == 0 && (TickMs() - t0) < 7000) {
                MEMORY_BASIC_INFORMATION mbi{};
                if (VirtualQueryEx(reader_.Handle(), reinterpret_cast<LPCVOID>(cur), &mbi,
                                   sizeof(mbi)) != sizeof(mbi)) {
                    break;
                }
                const std::uintptr_t rb = reinterpret_cast<std::uintptr_t>(mbi.BaseAddress);
                const std::size_t rs = static_cast<std::size_t>(mbi.RegionSize);
                if (rs == 0) break;
                const std::uintptr_t re = rb + rs;
                if (re <= cur) break;
                const bool okp = (mbi.State == MEM_COMMIT) &&
                                 ((mbi.Protect & PAGE_GUARD) == 0) &&
                                 ((mbi.Protect & PAGE_NOACCESS) == 0) &&
                                 MemoryReader::IsWritableProtection(mbi.Protect);
                if (okp) {
                    std::uintptr_t c = rb;
                    while (c + 4 <= re && a_head == 0 && (TickMs() - t0) < 7000) {
                        if (!reader_.ReadBytes(c, buf.data(), buf.size())) break;
                        for (std::size_t i = 0; i + 4 <= buf.size() && a_head == 0; i += 4) {
                            std::uint32_t v = 0;
                            std::memcpy(&v, buf.data() + i, 4);
                            if (static_cast<std::uintptr_t>(v) != position_base_) continue;
                            const std::uintptr_t node = c + i - 0x14;
                            if (node < 0x10000) continue;
                            unsigned char own[2] = {};
                            if (!reader_.ReadBytes(node + 0x0C, own, 2)) continue;
                            if (own[1] != 0) continue;
                            std::uintptr_t p = node;
                            int depth = 0;
                            while (depth < 64) {
                                std::uint32_t parent = 0;
                                if (!reader_.Read(p + 0x04, parent)) break;
                                if (parent == 0) break;
                                unsigned char pf[2] = {};
                                if (!reader_.ReadBytes(static_cast<std::uintptr_t>(parent) + 0x0C,
                                                       pf, 2)) {
                                    break;
                                }
                                if (pf[1] == 1) {
                                    std::vector<std::pair<std::uint32_t, std::uintptr_t>> probe;
                                    if (a_walk(static_cast<std::uintptr_t>(parent), probe) &&
                                        probe.size() >= 2) {
                                        a_head = static_cast<std::uintptr_t>(parent);
                                    }
                                    break;
                                }
                                p = parent;
                                ++depth;
                            }
                        }
                        c += buf.size();
                    }
                }
                cur = re;
            }
            if (a_head != 0) {
                a_state = 1;
                a_next = TickMs();
            }
        } else if (a_state == 1 &&
                   (Gm().name_off != 0 || TickMs() - a_next > 45000)) {
            a_state = 2;
            std::uint32_t rva = 0;
            std::uintptr_t where = 0;
            std::vector<std::pair<std::uint32_t, std::uintptr_t>> nodes;
            std::vector<std::uintptr_t> node_addrs;
            a_walk(a_head, nodes, &node_addrs);
            if (module_.base != 0) {
                const std::uintptr_t mod_end = module_.base +
                    static_cast<std::uintptr_t>(module_.size > 0 ? module_.size : 0x1800000u);
                std::vector<std::uint8_t> buf(0x10000, 0);
                std::uintptr_t cur = module_.base;
                while (cur < mod_end && where == 0) {
                    MEMORY_BASIC_INFORMATION mbi{};
                    if (VirtualQueryEx(reader_.Handle(), reinterpret_cast<LPCVOID>(cur), &mbi,
                                       sizeof(mbi)) != sizeof(mbi)) {
                        break;
                    }
                    const std::uintptr_t rb = reinterpret_cast<std::uintptr_t>(mbi.BaseAddress);
                    const std::size_t rs = static_cast<std::size_t>(mbi.RegionSize);
                    if (rs == 0) break;
                    const std::uintptr_t re = rb + rs;
                    if (re <= cur) break;
                    if (mbi.State == MEM_COMMIT &&
                        MemoryReader::IsWritableProtection(mbi.Protect)) {
                        std::uintptr_t c = rb;
                        while (c + 4 <= re && where == 0) {
                            if (!reader_.ReadBytes(c, buf.data(), buf.size())) break;
                            for (std::size_t i = 0; i + 4 <= buf.size(); i += 4) {
                                std::uint32_t v = 0;
                                std::memcpy(&v, buf.data() + i, 4);
                                if (static_cast<std::uintptr_t>(v) != a_head) continue;
                                bool inside_node = false;
                                for (const std::uintptr_t gmb_node_addr : node_addrs) {
                                    if (c + i >= gmb_node_addr &&
                                        c + i < gmb_node_addr + 0x18) {
                                        inside_node = true;
                                        break;
                                    }
                                }
                                if (inside_node) continue;
                                where = c + i;
                                rva = static_cast<std::uint32_t>(where - module_.base);
                                break;
                            }
                            c += buf.size();
                        }
                    }
                    cur = re;
                }
            }

            std::vector<std::uint8_t> player_bytes(0x600, 0);
            if (Gm().name_off != 0 &&
                reader_.ReadBytes(position_base_, player_bytes.data(), player_bytes.size())) {
                for (std::uint32_t off = 0; off + 4 <= 0x600 && a_type_off == 0; off += 4) {
                    std::uint32_t pv = 0;
                    std::memcpy(&pv, player_bytes.data() + off, 4);
                    if (pv != profile_.entities.player_type) continue;
                    bool ok = !nodes.empty();
                    if (!ok) break;
                    int seen = 0;
                    for (const auto& node : nodes) {
                        std::uint32_t tv = 0;
                        if (!reader_.Read(node.second + static_cast<std::uintptr_t>(off), tv)) {
                            ok = false;
                            break;
                        }
                        if (tv > 8) {
                            ok = false;
                            break;
                        }
                        const std::string nm = GmReadName(reader_, node.second);
                        const bool metin = nm.find("Metin") != std::string::npos;
                        if (metin && tv != profile_.entities.metin_type) {
                            ok = false;
                            break;
                        }
                        if (!metin && tv == profile_.entities.metin_type) {
                            ok = false;
                            break;
                        }
                        ++seen;
                    }
                    if (ok && seen >= 2) a_type_off = off;
                }
            }

            a_count = static_cast<int>(nodes.size());
            if (std::FILE* fp = std::fopen("C:\\GMB\\agac.txt", "w")) {
                std::fprintf(fp, "GMB_AGAC_V1 head=0x%X statik=0x%X rva=0x%X dugum=%d tur_off=0x%X isim_off=0x%X\n",
                             static_cast<unsigned int>(a_head), static_cast<unsigned int>(where),
                             rva, a_count, a_type_off, Gm().name_off);
                int printed = 0;
                for (const auto& node : nodes) {
                    if (printed >= 15) break;
                    float x = 0.0F;
                    float y = 0.0F;
                    if (!reader_.Read(node.second + static_cast<std::uintptr_t>(
                                          profile_.position_x_offset), x)) continue;
                    if (!reader_.Read(node.second + static_cast<std::uintptr_t>(
                                          profile_.position_y_offset), y)) continue;
                    std::uint32_t tv = 0;
                    if (a_type_off != 0) {
                        reader_.Read(node.second + static_cast<std::uintptr_t>(a_type_off), tv);
                    }
                    const std::string nm = GmReadName(reader_, node.second);
                    std::fprintf(fp, "  vid=%u obj=0x%X tur=%u x=%.1f y=%.1f ad=%s\n", node.first,
                                 static_cast<unsigned int>(node.second), tv,
                                 static_cast<double>(x), static_cast<double>(y), nm.c_str());
                    ++printed;
                }
                std::fclose(fp);
            }
        } else if (a_state == 2 && a_head != 0) {
            std::vector<std::pair<std::uint32_t, std::uintptr_t>> nodes;
            if (!a_walk(a_head, nodes)) {
                a_state = 0;
                a_next = TickMs() + 4000;
            } else if (nodes.size() >= 2) {
                frame.entities.clear();
                for (const auto& node : nodes) {
                    if (node.second == position_base_) continue;
                    Entity entity{};
                    float x = 0.0F;
                    float y = 0.0F;
                    if (!reader_.Read(node.second + static_cast<std::uintptr_t>(
                                          profile_.position_x_offset), x)) {
                        continue;
                    }
                    if (!reader_.Read(node.second + static_cast<std::uintptr_t>(
                                          profile_.position_y_offset), y)) {
                        continue;
                    }
                    if (!std::isfinite(x) || !std::isfinite(y) ||
                        std::fabs(x) > 1000000.0F || std::fabs(y) > 1000000.0F ||
                        (x == 0.0F && y == 0.0F)) {
                        continue;
                    }
                    std::uint32_t tv = 0;
                    if (a_type_off != 0) {
                        reader_.Read(node.second + static_cast<std::uintptr_t>(a_type_off), tv);
                    }
                    entity.id = node.first;
                    entity.address = node.second;
                    entity.x_offset = profile_.position_x_offset;
                    entity.y_offset = profile_.position_y_offset;
                    entity.x = x;
                    entity.y = y;
                    entity.distance = Distance2D(frame.player.x, frame.player.y, x, y);
                    entity.name = GmReadName(reader_, node.second);
                    if (tv == profile_.entities.metin_type) {
                        entity.kind = EntityKind::Metin;
                    } else if (tv == profile_.entities.player_type) {
                        entity.kind = EntityKind::Player;
                    } else if (tv == 1u) {
                        entity.kind = EntityKind::Npc;
                    } else if (tv == profile_.entities.monster_type) {
                        entity.kind = EntityKind::Monster;
                    } else {
                        entity.kind = EntityKind::Unknown;
                    }
                    if (entity.name.empty()) {
                        entity.name = "VID " + std::to_string(node.first);
                    }
                    frame.entities.push_back(std::move(entity));
                }
                if (!frame.entities.empty()) return;
            }
        }
    }
