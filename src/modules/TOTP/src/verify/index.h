#ifndef LOGIN_MANAGER_HPP
#define LOGIN_MANAGER_HPP

#include <iostream>
#include <string>
#include <openssl/sha.h>
#include <ctime>
#include <cstdlib>
#include <curl/curl.h>
#include "../wsDbConfig/wsDbConfig.h"
#include <jwt-cpp/jwt.h>

std::string hash_password(const std::string& password) {
    unsigned char hash[SHA256_DIGEST_LENGTH];
    SHA256(reinterpret_cast<const unsigned char*>(password.c_str()), password.size(), hash);
    
    std::string hashed_password;
    for (int i = 0; i < SHA256_DIGEST_LENGTH; ++i) {
        char buffer[3];
        snprintf(buffer, sizeof(buffer), "%02x", hash[i]);
        hashed_password += buffer;
    }
    return hashed_password;
}

class wsLogin {
public:
    std::string verify_credentials(wsDbConfig& dbConfig, const std::string& email, const std::string& otp) {
        try {
            pqxx::work W(*dbConfig.getConnection());  // Start transaction

            // Step 1: Check the `users` table
            std::string query_users = "SELECT email, whatsappnumber FROM users WHERE email = " + W.quote(email) + " OR whatsappnumber = " + W.quote(email) + ";";
            pqxx::result users_result = W.exec(query_users);

            if (!users_result.empty()) {
                std::string user_email = users_result[0][0].is_null() ? "" : users_result[0][0].as<std::string>();
                std::string whatsapp_number = users_result[0][1].is_null() ? "" : users_result[0][1].as<std::string>();

                // Use either `email` or `whatsappnumber` if one is null
                std::string valid_email = !user_email.empty() ? user_email : whatsapp_number;

                if (!valid_email.empty()) {
                    // Step 2: Check the `templvc` table with the valid email
                    std::string query_templvc = "SELECT otp, email FROM templvc WHERE email = " + W.quote(valid_email) + ";";
                    pqxx::result templvc_result = W.exec(query_templvc);

                    if (!templvc_result.empty()) {
                        std::string TempStoredOtp = templvc_result[0][0].as<std::string>();
                        bool valid_credentials = otp == TempStoredOtp;

                        if (valid_credentials) {
                            W.commit();
                            return generateToken(valid_email); // Return the generated token
                        }
                    }
                }
            }
            return ""; // No user found or invalid credentials
        } catch (const std::exception &e) {
            std::cerr << "Database error: " << e.what() << std::endl;
            return ""; // Handle error case
        }
    }
private:
    std::string generateToken(const std::string& email) {
        // Create a JWT token
        auto token = jwt::create()
                         .set_issuer("cashly")
                         .set_subject(email)
                         .set_payload_claim("token", jwt::claim(std::string("true")))
                         .sign(jwt::algorithm::hs256{"G$8a9Zq5@dR3^yX!7wKj*Ue2#fH6%tLp"});

        return token;
    }
};
#endif
